#include <openssl/crypto.h>
#include <openssl/evp.h>
#include "api/App.h"

namespace sw {
static const uint64_t HOUR = 3600000;

// scrypt (RFC 7914) from OpenSSL, N=2^14 r=8 p=5: about 16 MB and tens of milliseconds per guess.
// Each hash needs 16 MB, so only as many run at once as there are processor cores; the rest wait their
// turn. Without this, 64 people signing in together could use 1 GB and bring a small VM down.
class HashGate {
public:
    HashGate() {
        std::unique_lock<std::mutex> l(m());
        cv().wait(l, [] { return running() < std::max(1u, std::thread::hardware_concurrency()); });
        ++running();
    }
    ~HashGate() {
        std::lock_guard<std::mutex> l(m());
        --running();
        cv().notify_one();
    }

private:
    static std::mutex& m() {
        static std::mutex x;
        return x;
    }
    static std::condition_variable& cv() {
        static std::condition_variable x;
        return x;
    }
    static unsigned& running() {
        static unsigned x = 0;
        return x;
    }
};
static Hash32 slowHash(const std::string& password, const Salt16& salt) {
    HashGate gate;
    Hash32 h;
    if (EVP_PBE_scrypt(password.data(), password.size(), salt.data(), salt.size(), 1 << 14, 8, 5, 64 * 1024 * 1024,
                       h.data(), h.size()) != 1)
        throw std::runtime_error("password hashing failed");
    return h;
}
static Hash32 toHash(const std::string& raw) {
    Hash32 h;
    std::copy(raw.begin(), raw.end(), h.begin());
    return h;
}
static bool same(const Hash32& a, const Hash32& b) {
    return CRYPTO_memcmp(a.data(), b.data(), 32) == 0;
}
static Salt16 newSalt() {
    Salt16 s;
    std::string r = randomBytes(16);
    std::copy(r.begin(), r.end(), s.begin());
    return s;
}

static std::string cleanName(std::string u) {
    u = lower(u);
    if (u.size() < 3 || u.size() > 24) throw badInput("Usernames are 3 to 24 characters.");
    for (char c : u)
        if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '_' || c == '.'))
            throw badInput("Usernames can only use letters, numbers, dots and underscores.");
    return u;
}
static void checkPassword(const std::string& p, const std::string& user) {
    if (p.size() < 8) throw badInput("Passwords need at least 8 characters.");
    if (p.size() > 128) throw badInput("Passwords can be at most 128 characters.");
    if (lower(p) == user) throw badInput("Your password can't be your username.");
}
static std::string password(const Ctx& c, const char* key) {  // never trimmed or logged
    if (!c.body.contains(key) || !c.body[key].is_string()) throw badInput("Please enter a password.");
    return c.body[key].get<std::string>();
}
static std::string recoveryCode() {  // 80 random bits, easy to write down
    static const char* a = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
    std::string r = randomBytes(16), o;
    for (int i = 0; i < 16; ++i) {
        if (i && i % 4 == 0) o += '-';
        o += a[static_cast<unsigned char>(r[static_cast<size_t>(i)]) & 31];
    }
    return o;
}
static std::string plainCode(const std::string& c) {
    std::string o;
    for (char x : c)
        if (x != '-' && x != ' ') o += (x >= 'a' && x <= 'z') ? static_cast<char>(x - 32) : x;
    return o;
}
static Hash32 codeHash(const Salt16& s, const std::string& code) {
    return toHash(sha256(std::string(s.begin(), s.end()) + plainCode(code)));
}

static std::string openSession(Store& s, Txn& t, uint32_t user) {
    std::string token = hex(randomBytes(32));
    Session x;
    x.tokenHash = toHash(sha256(token));
    x.user = user;
    x.createdMs = nowMs();
    x.expiresMs = x.createdMs + static_cast<uint64_t>(s.config[SessionHours]) * HOUR;
    x.active = 1;
    uint32_t id = t.add(s.sessions, x);
    t.onCommit([&s, id] { s.indexSession(id); });
    return token;
}
static void closeSessions(Store& s, Txn& t, uint32_t user, uint32_t except) {
    std::vector<uint32_t> ids;
    s.sessionByToken.forEach([&](const std::string&, uint32_t id) {
        if (s.sessions.get(id)->user == user && id != except) ids.push_back(id);
    });
    for (uint32_t id : ids) {
        Session x = *s.sessions.get(id);
        x.active = 0;
        t.put(s.sessions, id, x);
        t.onCommit([&s, h = std::string(x.tokenHash.begin(), x.tokenHash.end())] { s.sessionByToken.erase(h); });
    }
}

void App::ensureAdmin() {
    if (settings.adminUser.empty() || settings.adminPassword.empty()) {
        bool any = false;
        for (auto& u : store.users.rows())
            any |= u.active && u.role == 1;
        if (!any)
            store.log(
                "there is no admin account yet: set SOUNDWAVE_ADMIN_USER and SOUNDWAVE_ADMIN_PASSWORD and restart");
        return;
    }
    std::string name = cleanName(settings.adminUser);
    {
        ReadLock l(store.mutex);
        if (auto* id = store.userByName.find(name)) {
            if (store.users.get(*id)->role != 1)
                store.log("SOUNDWAVE_ADMIN_USER already exists as an ordinary account; it was not promoted");
            return;
        }
    }
    checkPassword(settings.adminPassword, name);
    User u;
    u.username = name;
    u.display = "Admin";
    u.role = 1;
    u.active = 1;
    u.profile = Private;
    u.activity = Private;
    u.createdMs = nowMs();
    u.salt = newSalt();
    u.passHash = slowHash(settings.adminPassword, u.salt);
    queue->submit([&] {
        Txn t(store, Event::Register, 0);
        uint32_t id = t.add(store.users, u);
        t.subject(id);
        t.onCommit([this, id] { store.indexUser(id); });
        t.commit();
        return true;
    });
    store.log("created the admin account '" + name + "'");
}

void App::authRoutes(httplib::Server& s) {
    // Bloom filter first: "definitely free" needs no table lookup. A "maybe" is confirmed in the hash table.
    on(s, "GET", "/auth/username", Access::Anyone, [this](Ctx& c) {
        std::string n = cleanName(c.q("name"));
        ReadLock l(store.mutex);
        bool maybe = store.nameFilter->mightContain(n), taken = maybe && store.userByName.find(n);
        return json{{"username", n}, {"available", !taken}, {"checkedTable", maybe}};
    });

    on(s, "POST", "/auth/register", Access::Anyone, [this](Ctx& c) {
        if (store.config[RegistrationOpen] == 0) throw forbidden("New sign-ups are closed at the moment.");
        if (store.config[AppMode] != 0)
            throw ApiError(423, "read_only", "New accounts can't be created while SOUNDWAVE is locked.", 30);
        User u;
        u.username = cleanName(c.str("username", 1, 64, "Username"));
        u.display = c.str("display", 0, 40, "Display name");
        if (u.display.empty()) u.display = u.username;
        std::string pw = password(c, "password");
        checkPassword(pw, u.username);
        {
            ReadLock l(store.mutex);
            if (store.userByName.find(u.username)) throw ApiError(409, "taken", "That username is taken. Try another.");
        }
        std::string code = recoveryCode();
        u.salt = newSalt();
        u.passHash = slowHash(pw, u.salt);
        u.recoveryHash = codeHash(u.salt, code);
        u.active = 1;
        u.createdMs = nowMs();  // slow part, off the worker
        return queue->submit([&] {
            if (store.userByName.find(u.username)) throw ApiError(409, "taken", "That username is taken. Try another.");
            Txn t(store, Event::Register, 0);
            uint32_t id = t.add(store.users, u);
            t.subject(id);
            std::string token = openSession(store, t, id);
            t.onCommit([this, id] { store.indexUser(id); });
            t.commit();
            return json{{"token", token}, {"recoveryCode", code}, {"user", userJson(id, id)}};
        });
    });

    on(s, "POST", "/auth/login", Access::Anyone, [this](Ctx& c) {
        std::string name = lower(c.str("username", 1, 64, "Username")), pw = password(c, "password");
        {  // ten wrong tries per name in five minutes
            std::lock_guard<std::mutex> l(loginMutex_);
            if (auto* f = failedLogins_.find(name)) {
                std::vector<uint64_t> recent;
                for (uint64_t t : *f)
                    if (t + 300000 > nowMs()) recent.push_back(t);
                *f = recent;
                if (recent.size() >= 10)
                    throw ApiError(429, "too_many_attempts", "Too many wrong passwords. Try again in 5 minutes.", 300);
            }
        }
        User u;
        uint32_t id = 0;
        {
            ReadLock l(store.mutex);
            if (auto* p = store.userByName.find(name)) {
                id = *p;
                u = *store.users.get(id);
            }
        }
        Hash32 got = slowHash(pw.substr(0, 128), u.salt);  // same work whether or not the name exists
        if (!id || !u.active || u.simulated || !same(got, u.passHash)) {
            std::lock_guard<std::mutex> l(loginMutex_);
            if (auto* f = failedLogins_.find(name))
                f->push_back(nowMs());
            else {
                if (failedLogins_.size() > 10000) failedLogins_ = {};
                failedLogins_.insert(name, {nowMs()});
            }
            throw ApiError(401, "wrong_login", "That username and password don't match.");
        }
        {
            std::lock_guard<std::mutex> l(loginMutex_);
            failedLogins_.erase(name);
        }
        return queue->submit([&] {
            Txn t(store, Event::Login, id, id);
            std::string token = openSession(store, t, id);
            t.commit();
            return json{{"token", token}, {"user", userJson(id, id)}, {"admin", u.role == 1}};
        });
    });

    on(s, "POST", "/auth/logout", Access::SignedIn, [this](Ctx& c) {
        return queue->submit([&] {
            Txn t(store, Event::Logout, c.user, c.user);
            Session x = *store.sessions.get(c.session);
            x.active = 0;
            t.put(store.sessions, c.session, x);
            t.onCommit([&] { store.sessionByToken.erase(std::string(x.tokenHash.begin(), x.tokenHash.end())); });
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "POST", "/auth/refresh", Access::SignedIn, [this](Ctx& c) {  // new token, old one stops working
        return queue->submit([&] {
            Txn t(store, Event::Login, c.user, c.user);
            Session x = *store.sessions.get(c.session);
            if (!x.active) throw ApiError(401, "signed_out", "Please sign in again.");
            x.active = 0;
            t.put(store.sessions, c.session, x);
            t.onCommit([&] { store.sessionByToken.erase(std::string(x.tokenHash.begin(), x.tokenHash.end())); });
            std::string token = openSession(store, t, c.user);
            t.commit();
            return json{{"token", token}};
        });
    });

    // Forgot password: no email service exists, so the one-time code shown at sign-up is the proof.
    on(s, "POST", "/auth/reset", Access::Anyone, [this](Ctx& c) {
        std::string name = lower(c.str("username", 1, 64, "Username")),
                    code = c.str("recoveryCode", 1, 40, "Recovery code"), pw = password(c, "password");
        checkPassword(pw, name);
        User u;
        uint32_t id = 0;
        {
            ReadLock l(store.mutex);
            if (auto* p = store.userByName.find(name)) {
                id = *p;
                u = *store.users.get(id);
            }
        }
        if (!id || !u.active || u.simulated || !same(codeHash(u.salt, code), u.recoveryHash))
            throw ApiError(401, "wrong_code", "That username and recovery code don't match.");
        Salt16 salt = newSalt();
        Hash32 h = slowHash(pw, salt);
        std::string next = recoveryCode();
        return queue->submit([&] {
            User x = *store.users.get(id);
            if (!same(x.recoveryHash, u.recoveryHash))
                throw ApiError(401, "wrong_code", "That recovery code has already been used.");
            Txn t(store, Event::PasswordChange, id, id);
            x.salt = salt;
            x.passHash = h;
            x.recoveryHash = codeHash(salt, next);
            t.put(store.users, id, x);
            closeSessions(store, t, id, 0);
            std::string token = openSession(store, t, id);
            t.commit();
            return json{{"token", token}, {"recoveryCode", next}, {"user", userJson(id, id)}};
        });
    });
    on(s, "POST", "/auth/password", Access::SignedIn, [this](Ctx& c) {
        std::string old = password(c, "current"), pw = password(c, "password");
        User u;
        {
            ReadLock l(store.mutex);
            u = *store.users.get(c.user);
        }
        checkPassword(pw, u.username);
        if (!same(slowHash(old.substr(0, 128), u.salt), u.passHash))
            throw ApiError(401, "wrong_login", "Your current password isn't right.");
        Salt16 salt = newSalt();
        Hash32 h = slowHash(pw, salt);
        std::string code = recoveryCode();
        return queue->submit([&] {
            Txn t(store, Event::PasswordChange, c.user, c.user);
            User x = *store.users.get(c.user);
            x.salt = salt;
            x.passHash = h;
            x.recoveryHash = codeHash(salt, code);
            t.put(store.users, c.user, x);
            closeSessions(store, t, c.user, c.session);
            t.commit();
            return json{{"ok", true}, {"recoveryCode", code}};
        });
    });

    on(s, "GET", "/users/me", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        const User& u = *store.users.get(c.user);
        json o = userJson(c.user, c.user);
        o["bio"] = u.bio;
        o["language"] = u.language;
        o["admin"] = u.role == 1;
        o["profileVisibility"] = u.profile == Public ? "public" : "private";
        o["activityVisibility"] = u.activity == Public ? "public" : u.activity == Followers ? "followers" : "private";
        o["createdMs"] = u.createdMs;
        o["mode"] = store.config[AppMode];
        o["plan"] = u.plan && u.planUntil > nowMs() ? u.plan & 0x7f : 0;
        o["planUntil"] = u.planUntil;
        o["maxUploadMb"] = store.config[MaxUploadMb];
        o["allowances"] = json::array();
        for (Limit x : {Limit::Uploads, Limit::Messages, Limit::PlaylistEdits, Limit::Searches})
            o["allowances"].push_back(allowance(c.user, x));
        return o;
    });
    on(s, "PUT", "/users/me", Access::SignedIn, [this](Ctx& c) {
        return queue->submit([&] {
            User u = *store.users.get(c.user);
            if (c.body.contains("display")) u.display = c.str("display", 1, 40, "Display name");
            if (c.body.contains("bio")) u.bio = c.str("bio", 0, 150, "Bio");
            if (c.body.contains("language")) u.language = c.str("language", 0, 16, "Language");
            if (c.body.contains("profileVisibility")) {
                std::string v = c.str("profileVisibility", 1, 16, "Profile visibility");
                if (v != "public" && v != "private") throw badInput("Profile visibility must be public or private.");
                u.profile = v == "public" ? Public : Private;
            }
            if (c.body.contains("activityVisibility")) {
                std::string v = c.str("activityVisibility", 1, 16, "Activity visibility");
                if (v != "public" && v != "followers" && v != "private")
                    throw badInput("Activity visibility must be public, followers or private.");
                u.activity = v == "public" ? Public : v == "followers" ? Followers : Private;
            }
            Txn t(store, Event::ProfileEdit, c.user, c.user);
            t.put(store.users, c.user, u);
            t.commit();
            return userJson(c.user, c.user);
        });
    });
    on(s, "POST", "/users/me/delete", Access::SignedIn, [this](Ctx& c) {
        std::string pw = password(c, "password");
        User u;
        {
            ReadLock l(store.mutex);
            u = *store.users.get(c.user);
        }
        if (!same(slowHash(pw.substr(0, 128), u.salt), u.passHash))
            throw ApiError(401, "wrong_login", "That password isn't right, so nothing was deleted.");
        if (u.role == 1) throw forbidden("The admin account can't be deleted from here.");
        return queue->submit([&] {
            Txn t(store, Event::AccountDelete, c.user, c.user);
            User x;
            x.username = "deleted" + std::to_string(c.user);
            x.display = "Deleted account";
            x.createdMs = u.createdMs;
            t.put(store.users, c.user, x);
            closeSessions(store, t, c.user, 0);
            for (uint32_t p : store.playlistsByOwner.of(c.user)) {
                Playlist y = *store.playlists.get(p);
                y.active = 0;
                t.put(store.playlists, p, y);
            }
            for (auto* tab : {&store.likes, &store.follows})
                for (uint32_t i = 1; i <= tab->count(); ++i) {
                    Link y = *tab->get(i);
                    bool other = y.kind == FollowUser || y.kind == BlockUser;
                    if (y.active && (y.from == c.user || (other && y.to == c.user))) {
                        y.active = 0;
                        t.put(*tab, i, y);
                    }
                }
            for (uint32_t m : store.membersByUser.of(c.user)) {
                Member y = *store.members.get(m);
                y.state = 2;
                t.put(store.members, m, y);
            }
            for (uint32_t i = 1; i <= store.songs.count(); ++i)
                if (store.songs.get(i)->uploader == c.user && store.songs.get(i)->active) {
                    Song y = *store.songs.get(i);
                    y.active = 0;
                    t.put(store.songs, i, y);
                    t.removeVector(store.vectorOfSong[i]);
                }
            t.onCommit([this, n = u.username] {
                store.userByName.erase(n);
                search.rebuild();
            });
            t.commit();
            return json{{"ok", true}};
        });
    });

    on(s, "POST", "/users/me/avatar", Access::SignedIn, [this](Ctx& c) {
        if (!c.req.has_file("image")) throw badInput("Choose a picture first.");
        const std::string& b = c.req.get_file_value("image").content;
        if (b.size() > 1024 * 1024) throw ApiError(413, "too_large", "Pictures can be up to 1 MB.");
        bool ok = b.compare(0, 8, "\x89PNG\r\n\x1a\n") == 0 || b.compare(0, 3, "\xFF\xD8\xFF") == 0 ||
                  (b.size() > 12 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WEBP") == 0);
        if (!ok) throw badInput("That file isn't a PNG, JPEG or WebP picture.");
        return queue->submit([&] {
            User u = *store.users.get(c.user);
            ++u.avatarVersion;
            atomicWrite(
                store.dir / "assets" / ("avatar_" + std::to_string(c.user) + "_" + std::to_string(u.avatarVersion)),
                Blob(b.begin(), b.end()));
            Txn t(store, Event::ProfileEdit, c.user, c.user);
            t.put(store.users, c.user, u);
            t.commit();
            std::error_code e;
            fs::remove(
                store.dir / "assets" / ("avatar_" + std::to_string(c.user) + "_" + std::to_string(u.avatarVersion - 1)),
                e);
            return userJson(c.user, c.user);
        });
    });
    on(s, "GET", "/users/:id/avatar", Access::Anyone, [this](Ctx& c) -> json {
        uint32_t v = 0;
        {
            ReadLock l(store.mutex);
            auto* u = store.users.get(c.id());
            if (!u || !u->active || !(v = u->avatarVersion)) throw notFound("That picture");
        }
        Blob b = readAll(store.dir / "assets" / ("avatar_" + std::to_string(c.id()) + "_" + std::to_string(v)));
        c.res.set_header("Cache-Control", "public, max-age=86400");
        c.res.set_content(std::string(b.begin(), b.end()), b[0] == 0x89   ? "image/png"
                                                           : b[0] == 0xFF ? "image/jpeg"
                                                                          : "image/webp");
        return nullptr;
    });
}

}  // namespace sw

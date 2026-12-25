#include "api/App.h"
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include <openssl/rand.h>
#include <sys/file.h>
#include <cmath>

namespace sw {

std::string sha256(const std::string& s) {
    std::string o(32, 0);
    unsigned n = 0;
    EVP_Digest(s.data(), s.size(), reinterpret_cast<unsigned char*>(&o[0]), &n, EVP_sha256(), nullptr);
    return o;
}
std::string hex(const std::string& r) {
    static const char* d = "0123456789abcdef";
    std::string o;
    for (unsigned char c : r) {
        o += d[c >> 4];
        o += d[c & 15];
    }
    return o;
}
std::string randomBytes(size_t n) {
    std::string s(n, 0);
    if (RAND_bytes(reinterpret_cast<unsigned char*>(&s[0]), static_cast<int>(n)) != 1)
        throw std::runtime_error("no secure randomness available");
    return s;
}

Settings Settings::fromEnv() {
    Settings s;
    auto get = [](const char* k, std::string& v) {
        if (const char* e = std::getenv(k)) v = e;
    };
    get("SOUNDWAVE_HOST", s.host);
    get("SOUNDWAVE_DATA_DIR", s.dataDir);
    get("SOUNDWAVE_SEED_DIR", s.seedDir);
    get("SOUNDWAVE_FRONTEND_ORIGIN", s.origin);
    get("SOUNDWAVE_ADMIN_USER", s.adminUser);
    get("SOUNDWAVE_ADMIN_PASSWORD", s.adminPassword);
    std::string p;
    get("SOUNDWAVE_PORT", p);
    if (!p.empty()) s.port = std::stoi(p);
    std::string q;
    get("SOUNDWAVE_QUEUE_CAPACITY", q);
    if (!q.empty()) s.queueCapacity = std::stoul(q);
    if (s.port < 1 || s.port > 65535) throw std::runtime_error("SOUNDWAVE_PORT must be between 1 and 65535");
    if (s.origin == "*")
        throw std::runtime_error("SOUNDWAVE_FRONTEND_ORIGIN must be the frontend's exact address, not *");
    return s;
}

// ---------------------------------------------------------------- request context
uint32_t Ctx::id(const char* name) const {
    auto it = req.path_params.find(name);
    if (it == req.path_params.end() || it->second.empty() || it->second.size() > 9 ||
        it->second.find_first_not_of("0123456789") != std::string::npos)
        throw badInput("That address contains an invalid id.");
    return static_cast<uint32_t>(std::stoul(it->second));
}
int Ctx::qInt(const char* name, int def, int lo, int hi) const {
    if (!req.has_param(name)) return def;
    try {
        return std::min(hi, std::max(lo, std::stoi(req.get_param_value(name))));
    } catch (...) {
        throw badInput(std::string(name) + " must be a number.");
    }
}
static bool validUtf8(const std::string& s) {
    for (size_t i = 0; i < s.size();) {
        unsigned char c = static_cast<unsigned char>(s[i]);
        size_t n = c < 0x80 ? 1 : (c >> 5) == 6 ? 2 : (c >> 4) == 14 ? 3 : (c >> 3) == 30 ? 4 : 0;
        if (!n || i + n > s.size() || (c < 0x20 && c != '\n' && c != '\t') || c == 0x7f) return false;
        for (size_t k = 1; k < n; ++k)
            if ((static_cast<unsigned char>(s[i + k]) & 0xC0) != 0x80) return false;
        i += n;
    }
    return true;
}
std::string Ctx::str(const char* key, size_t lo, size_t hi, const char* label) const {
    std::string s;
    if (body.contains(key)) {
        if (!body[key].is_string()) throw badInput(std::string(label) + " must be text.");
        s = body[key].get<std::string>();
    }
    if (!validUtf8(s)) throw badInput(std::string(label) + " contains characters that can't be used.");
    size_t a = s.find_first_not_of(" \t\n"), b = s.find_last_not_of(" \t\n");
    s = a == std::string::npos ? "" : s.substr(a, b - a + 1);
    if (s.size() < lo)
        throw badInput(lo == 1 ? std::string(label) + " can't be empty."
                               : std::string(label) + " needs at least " + std::to_string(lo) + " characters.");
    if (s.size() > hi) throw badInput(std::string(label) + " is too long (limit " + std::to_string(hi) + ").");
    return s;
}
uint32_t Ctx::num(const char* key) const {
    if (!body.contains(key) || !body[key].is_number_unsigned() || body[key].get<uint64_t>() > 0xFFFFFFFFull)
        throw badInput(std::string(key) + " must be a whole number.");
    return body[key].get<uint32_t>();
}
bool Ctx::flag(const char* key, bool def) const {
    return body.contains(key) && body[key].is_boolean() ? body[key].get<bool>() : def;
}

// ---------------------------------------------------------------- lifecycle
App::App(Settings s) : settings(std::move(s)), secret_(randomBytes(32)) {}
App::~App() {
    stop();
}

void App::open() {
    fs::path d = settings.dataDir;
    fs::create_directories(d);
    lockFd_ = ::open((d / ".lock").c_str(), O_CREAT | O_RDWR, 0600);
    if (lockFd_ < 0 || ::flock(lockFd_, LOCK_EX | LOCK_NB) != 0)
        throw std::runtime_error("another SOUNDWAVE process is already using this data folder");
    store.open(d);
    fs::path weights = d / "model_weights.bin", seeded = fs::path(settings.seedDir) / "model_weights.bin";
    if (!fs::exists(weights) && fs::exists(seeded)) atomicWrite(weights, readAll(seeded));
    try {
        model.load(weights, d / "embedding_cache.bin");
    } catch (const std::exception& e) {
        model.setProblem(e.what());
        store.log(std::string("MOOD SEARCH IS OFF: ") + e.what());
    }
    search.rebuild();
    queue = std::make_unique<RequestQueue>(store, settings.queueCapacity);
    queue->start();
    ensureAdmin();
}
void App::stop() {
    simStop_ = true;
    importer.cancel();
    if (simThread_.joinable()) simThread_.join();
    if (importThread_.joinable()) importThread_.join();
    if (queue) {
        queue->stop();
        model.cache.save();
        queue.reset();
    }
    if (lockFd_ >= 0) {
        ::close(lockFd_);
        lockFd_ = -1;
    }
}

// ---------------------------------------------------------------- request pipeline
void App::cors(const httplib::Request& req, httplib::Response& res) const {
    res.set_header("X-Content-Type-Options", "nosniff");
    res.set_header("Vary", "Origin");
    if (!settings.origin.empty() && req.get_header_value("Origin") == settings.origin)
        res.set_header("Access-Control-Allow-Origin", settings.origin);
}
static void sendError(httplib::Response& res, int status, const std::string& code, const std::string& msg,
                      int retry = 0) {
    res.status = status;
    if (retry) res.set_header("Retry-After", std::to_string(retry));
    json e = {{"error", {{"code", code}, {"message", msg}}}};
    if (retry) e["error"]["retryAfterSec"] = retry;
    res.set_content(e.dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
}

void App::handle(const httplib::Request& req, httplib::Response& res, Access access, const Handler& h, bool mutates) {
    ++requests_;
    cors(req, res);
    try {
        Ctx c{req, res};
        std::string auth = req.get_header_value("Authorization");
        if (auth.rfind("Bearer ", 0) == 0) {
            std::string hash = sha256(auth.substr(7));
            ReadLock l(store.mutex);
            if (const uint32_t* sid = store.sessionByToken.find(hash)) {
                const Session& s = *store.sessions.get(*sid);
                if (s.active && s.expiresMs > nowMs() && store.users.get(s.user)->active) {
                    c.user = s.user;
                    c.session = *sid;
                    c.admin = store.users.get(s.user)->role == 1;
                }
            }
        }
        if (access != Access::Anyone && !c.user) throw ApiError(401, "signed_out", "Please sign in again.");
        if (access == Access::Admin && !c.admin) throw forbidden("Only an admin can do this.");
        int64_t mode = store.config[AppMode];
        bool always = req.path.rfind("/auth/", 0) == 0 || req.path == "/status";
        if (!c.admin && !always) {
            if (mode == 2)
                throw ApiError(503, "paused", "SOUNDWAVE is paused by an admin. Please check back soon.", 30);
            if (mode == 1 && mutates && req.path != "/search/semantic")
                throw ApiError(423, "read_only",
                               "SOUNDWAVE is read-only right now. You can listen and browse, but changes are off.", 30);
        }
        if (c.user) {
            std::lock_guard<std::mutex> l(seenMutex_);
            if (lastSeen_.size() <= c.user) lastSeen_.resize(c.user + 1, 0);
            lastSeen_[c.user] = nowMs();
        }
        if (mutates && !req.is_multipart_form_data() && !req.body.empty()) {
            if (req.body.size() > 64 * 1024) throw ApiError(413, "too_large", "That request is too large.");
            c.body = json::parse(req.body, nullptr, false);
            if (!c.body.is_object()) throw badInput("The request body must be a JSON object.");
        }
        json out = h(c);
        if (!out.is_null())
            res.set_content(out.dump(-1, ' ', false, json::error_handler_t::replace), "application/json");
    } catch (const ApiError& e) {
        sendError(res, e.status, e.code, e.what(), e.retryAfterSec);
    } catch (const NeedsStructure& e) {
        res.status = 501;
        res.set_content(
            json{{"error",
                  {{"code", "needs_structure"},
                   {"structure", e.structure},
                   {"file", std::string("backend/include/student/") + e.file},
                   {"message", std::string("This feature is waiting for the team's own ") + e.structure + "."}}}}
                .dump(),
            "application/json");
    } catch (const json::exception&) {
        sendError(res, 400, "invalid_input", "One of the values sent has the wrong type.");
    } catch (const CorruptData& e) {
        store.log(req.path + ": " + e.what());
        sendError(res, 500, "damaged_data",
                  "Some stored data is damaged and could not be read. The details are in the server log.");
    } catch (const std::exception& e) {
        store.log(req.method + " " + req.path + " failed: " + e.what());
        sendError(res, 500, "server_error", "Something went wrong on the server. Nothing was changed.");
    }
}

void App::on(httplib::Server& s, const char* method, const std::string& path, Access a, Handler h) {
    std::string m = method;
    bool mutates = m != "GET";
    auto f = [this, a, h = std::move(h), mutates](const httplib::Request& q, httplib::Response& r) {
        handle(q, r, a, h, mutates);
    };
    if (m == "GET")
        s.Get(path, f);
    else if (m == "POST")
        s.Post(path, f);
    else if (m == "PUT")
        s.Put(path, f);
    else
        s.Delete(path, f);
}

void App::routes(httplib::Server& s) {
    s.set_payload_max_length(52 * 1024 * 1024);
    s.set_read_timeout(20);
    s.set_write_timeout(20);
    s.set_keep_alive_max_count(200);
    s.set_keep_alive_timeout(10);
    s.set_tcp_nodelay(true);
    s.Options(".*", [this](const httplib::Request& q, httplib::Response& r) {
        cors(q, r);
        r.status = 204;
        r.set_header("Access-Control-Allow-Methods", "GET, POST, PUT, DELETE");
        r.set_header("Access-Control-Allow-Headers", "Authorization, Content-Type");
        r.set_header("Access-Control-Max-Age", "600");
    });
    s.set_error_handler([this](const httplib::Request& q, httplib::Response& r) {
        if (!r.body.empty()) return;
        cors(q, r);
        if (r.status == 404)
            sendError(r, 404, "not_found", "There is nothing at this address.");
        else if (r.status == 413)
            sendError(r, 413, "too_large", "That file is too large.");
        else if (r.status >= 400)
            sendError(r, r.status, "bad_request", "The server could not understand that request.");
    });
    on(s, "GET", "/status", Access::Anyone, [this](Ctx&) {
        return json{{"ok", store.healthy()},
                    {"mode", store.config[AppMode]},
                    {"registrationOpen", store.config[RegistrationOpen] == 1},
                    {"moodSearch", model.ready()}};
    });
    authRoutes(s);
    catalogueRoutes(s);
    libraryRoutes(s);
    playlistRoutes(s);
    socialRoutes(s);
    messageRoutes(s);
    discoveryRoutes(s);
    roomRoutes(s);
    adminRoutes(s);
    billingRoutes(s);
    audioRoutes(s);
}

// ---------------------------------------------------------------- X-per-Y allowances
struct LimitSpec {
    Cfg max, window;
    const char* noun;
};
static LimitSpec specOf(Limit l) {
    switch (l) {
        case Limit::Uploads:
            return {UploadLimit, UploadWindowMin, "upload"};
        case Limit::Messages:
            return {MessageLimit, MessageWindowMin, "message"};
        case Limit::PlaylistEdits:
            return {PlaylistLimit, PlaylistWindowMin, "playlist change"};
        default:
            return {SearchLimit, SearchWindowMin, "mood search"};
    }
}
static std::string span(uint64_t ms) {
    uint64_t s = (ms + 999) / 1000;
    if (s < 90) return std::to_string(s) + " seconds";
    if (s < 5400) return std::to_string((s + 30) / 60) + " minutes";
    return std::to_string((s + 1800) / 3600) + " hours";
}
static json allowanceView(const std::string& noun, int64_t max, int64_t used, uint64_t leftMs) {
    int64_t rem = std::max<int64_t>(0, max - used);
    auto plural = [&](int64_t n) {
        return noun + (n == 1 ? "" : noun == "mood search" ? "es" : "s");
    };
    std::string msg = rem ? "You have " + std::to_string(rem) + " " + plural(rem) + " left."
                          : "You've used all " + std::to_string(max) + " of your " + plural(2) + ".";
    return {{"action", noun},
            {"limit", max},
            {"remaining", rem},
            {"resetsInSec", (leftMs + 999) / 1000},
            {"message", msg + " Your allowance resets in " + span(leftMs) + "."}};
}
struct Window {
    int64_t max, used;
    uint64_t leftMs;
};
static Window windowOf(const Store& store, uint32_t user, Limit l) {
    LimitSpec sp = specOf(l);
    const int64_t multiplier[] = {1, 2, 5};  // free, student, premium
    const User& u = *store.users.get(user);
    int plan = u.planUntil > nowMs() ? std::min<int>(u.plan & 0x7f, 2) : 0;
    uint64_t length = static_cast<uint64_t>(store.config[sp.window]) * 60000, now = nowMs();
    Window w{store.config[sp.max] * multiplier[plan], 0, length};
    if (const uint32_t* row = store.usageRow.find((uint64_t(user) << 8) | uint8_t(l))) {
        const Usage& g = *store.usage.get(*row);
        if (g.windowStartMs + length > now) {
            w.used = g.used;
            w.leftMs = g.windowStartMs + length - now;
        }
    }
    return w;
}
json App::allowance(uint32_t user, Limit l) const {
    Window w = windowOf(store, user, l);
    return allowanceView(specOf(l).noun, w.max, w.used, w.leftMs);
}
json App::spend(Txn& t, uint32_t user, Limit l) {
    Window w = windowOf(store, user, l);
    if (w.used >= w.max) {
        json a = allowanceView(specOf(l).noun, w.max, w.used, w.leftMs);
        throw ApiError(429, "limit_reached", a["message"], a["resetsInSec"].get<int>());
    }
    uint64_t key = (uint64_t(user) << 8) | uint8_t(l),
             win = static_cast<uint64_t>(store.config[specOf(l).window]) * 60000;
    if (const uint32_t* row = store.usageRow.find(key)) {
        Usage g = *store.usage.get(*row);
        if (g.windowStartMs + win <= nowMs()) {
            g.windowStartMs = nowMs();
            g.used = 0;
        }
        ++g.used;
        t.put(store.usage, *row, g);
    } else {
        Usage g;
        g.user = user;
        g.action = uint8_t(l);
        g.windowStartMs = nowMs();
        g.used = 1;
        uint32_t id = t.add(store.usage, g);
        t.onCommit([this, key, id] { store.usageRow.insert(key, id); });
    }
    return allowanceView(specOf(l).noun, w.max, w.used + 1, w.leftMs);
}

std::string App::ticket(uint32_t song,
                        uint32_t user) const {  // lets an <audio> element, which can't send headers, prove who it is
    std::string body =
        std::to_string(song) + "." + std::to_string(user) + "." + std::to_string(nowMs() / 1000 + 6 * 3600);
    unsigned char mac[32];
    unsigned n = 0;
    HMAC(EVP_sha256(), secret_.data(), static_cast<int>(secret_.size()),
         reinterpret_cast<const unsigned char*>(body.data()), body.size(), mac, &n);
    return body + "." + hex(std::string(reinterpret_cast<char*>(mac), 32));
}

}  // namespace sw

#include <cmath>
#include "api/App.h"

namespace sw {
void App::discoveryRoutes(httplib::Server& s) {
    // The whole Room 3 -> Room 4 path: text -> our network -> vector -> search -> ranking.
    on(s, "POST", "/search/semantic", Access::SignedIn, [this](Ctx& c) {
        std::string q = c.str("query", 2, 200, "Search"), lang = c.str("language", 0, 16, "Language"),
                    metric = c.str("metric", 0, 12, "Metric");
        Mode mode = parseMode(c.str("mode", 0, 8, "Mode"));
        if (!metric.empty() && metric != "cosine" && metric != "euclidean")
            throw badInput("Metric must be cosine or euclidean.");
        auto e = model.embed(q);
        json left = queue->submit([&] {
            Txn t(store, Event::Usage, c.user);
            json a = spend(t, c.user, Limit::Searches);
            t.commit();
            return a;
        });
        ReadLock l(store.mutex);
        auto r =
            search.search(e.v, 40, metric == "euclidean" ? Metric::Euclidean : Metric::Cosine, mode, [&](uint32_t id) {
                return canHear(id, c.user) && (lang.empty() || store.songs.get(id)->language == lang);
            });
        ++searches_;
        searchMicros_ += static_cast<uint64_t>(r.ms * 1000);
        json heard = json::array();
        std::vector<size_t> idx;
        for (size_t i = 0; i < DIM; ++i)
            if (std::fabs(2 * e.v[i] - 1) > 0.25f) idx.push_back(i);
        sortArray(idx, [&](size_t a, size_t b) {
            return std::fabs(e.v[a] - .5f) > std::fabs(e.v[b] - .5f) ||
                   (std::fabs(e.v[a] - .5f) == std::fabs(e.v[b] - .5f) && a < b);
        });
        for (size_t i : idx)
            heard.push_back({{"name", ATTRIBUTES[i]}, {"value", std::round(e.v[i] * 100) / 100}});
        json a = json::array();
        for (auto& x :
             rank(r.hits, c.user,
                  static_cast<size_t>(c.body.value("limit", 15) < 1 ? 15 : std::min(40, c.body.value("limit", 15))),
                  true, &e.v))
            if (x.similarity > 0.05f) {
                json j = songJson(x.song, c.user);
                j["match"] = std::round(x.similarity * 100) / 100;
                j["why"] = x.why;
                a.push_back(j);
            }
        json qv = json::array();
        for (float f : e.v)
            qv.push_back(std::round(f * 100) / 100);
        return json{{"query", q},
                    {"heard", heard},
                    {"vector", qv},
                    {"unknownWords", e.unknown},
                    {"results", a},
                    {"allowance", left},
                    {"stats",
                     {{"modeAsked", modeName(mode)},
                      {"modeUsed", modeName(r.used)},
                      {"fallback", r.fallback},
                      {"vectorsChecked", r.examined},
                      {"vectorsTotal", store.vectors.size()},
                      {"searchMs", r.ms},
                      {"modelMs", e.ms},
                      {"cached", e.cached}}}};
    });
    // The landing page's live demo: three results and their audio, no account, a few tries per visitor.
    on(s, "POST", "/public/mood", Access::Anyone, [this](Ctx& c) {
        std::string who = c.req.remote_addr;
        if (who == "127.0.0.1" &&
            c.req.has_header("X-Forwarded-For")) {  // set by our own Caddy; the last entry is the one it saw
            std::string f = c.req.get_header_value("X-Forwarded-For");
            size_t comma = f.rfind(',');
            who = comma == std::string::npos ? f : f.substr(comma + 1);
        }
        std::string q = c.str("query", 2, 200, "Search");
        auto e = model.embed(q);
        {
            std::lock_guard<std::mutex> l(visitorMutex_);
            if (visitors_.size() > 10000) visitors_ = {};
            auto* v = visitors_.find(who);
            if (!v || v->first + 300000 < nowMs())
                visitors_.insert(who, {nowMs(), 1});
            else if (++v->second > 10)
                throw ApiError(429, "limit_reached",
                               "That's all the free tries for now. Create an account to keep going.", 300);
        }
        ReadLock l(store.mutex);
        auto r = search.search(e.v, 60, Metric::Cosine, Mode::Exact,
                               [&](uint32_t id) { return canHear(id, 0) && !store.songs.get(id)->uploader; });
        json a = json::array(), qv = json::array();
        for (auto& x : rank(r.hits, 0, 3, true, &e.v)) {
            json s = songJson(x.song, 0);
            a.push_back({{"title", s["title"]},
                         {"artist", s["artist"]["name"]},
                         {"vector", s["vector"]},
                         {"match", std::round(x.similarity * 100) / 100},
                         {"url", "/audio/" + std::to_string(x.song) + "?t=" + ticket(x.song, 0)}});
        }
        for (float f : e.v)
            qv.push_back(std::round(f * 100) / 100);
        return json{{"vector", qv}, {"unknownWords", e.unknown}, {"results", a}};
    });
    on(s, "GET", "/songs/:id/similar", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        uint32_t id = c.id();
        needSong(id, c.user);
        auto* it = store.vectors.find(store.vectorOfSong[id]);
        json a = json::array();
        if (!it) return json{{"songs", a}};
        auto r = search.search(it->v, 20, Metric::Cosine, Mode::Exact,
                               [&](uint32_t x) { return x != id && canHear(x, c.user); });
        for (auto& x : rank(r.hits, c.user, 8, true)) {
            json j = songJson(x.song, c.user);
            j["match"] = std::round(x.similarity * 100) / 100;
            a.push_back(j);
        }
        return json{{"songs", a}};
    });
    on(s, "POST", "/songs/:id/feedback", Access::SignedIn, [this](Ctx& c) {
        uint32_t id = c.id();
        if (!c.body.contains("value") || !c.body["value"].is_number_integer())
            throw badInput("Feedback must be 1, 0 or -1.");
        int v = c.body["value"];
        return queue->submit([&] {
            needSong(id, c.user);
            Txn t(store, Event::Feedback, c.user, id);
            t.setLink(MoreLike, c.user, id, v > 0);
            t.setLink(LessLike, c.user, id, v < 0);
            t.commit();
            return json{{"ok", true}};
        });
    });

    static const struct {
        const char *key, *title;
        std::vector<std::pair<const char*, float>> want;
    } MOODS[] = {{"rainy", "Rain on the window", {{"rainy", 1}, {"calm", .9f}}},
                 {"focus", "Study hours", {{"focus", 1}, {"instrumental", .9f}, {"calm", .8f}}},
                 {"workout", "One more set", {{"workout", 1}, {"energetic", 1}, {"intense", .8f}}},
                 {"party", "Mehndi night", {{"party", 1}, {"danceable", 1}, {"happy", .9f}}},
                 {"heartbreak", "Dil toot gaya", {{"sad", 1}, {"calm", .7f}}},
                 {"romantic", "For someone", {{"romantic", 1}, {"calm", .7f}}},
                 {"travel", "Long drive", {{"travel", 1}, {"bright", .7f}}},
                 {"night", "After midnight", {{"night", 1}, {"dark", .6f}}},
                 {"nostalgic", "Purani yaadein", {{"nostalgic", 1}, {"retro", .9f}}},
                 {"spiritual", "Rooh", {{"spiritual", 1}, {"calm", .7f}}}};
    auto moodVec = [](const auto& m) {
        Vec v;
        v.fill(0.5f);
        for (auto& w : m.want)
            v[static_cast<size_t>(attributeIndex(w.first))] = w.second;
        return v;
    };
    on(s, "GET", "/discover/moods", Access::SignedIn, [this, moodVec](Ctx& c) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (auto& m : MOODS) {
            auto r = search.search(moodVec(m), 1, Metric::Cosine, Mode::Exact,
                                   [&](uint32_t x) { return canHear(x, c.user); });
            json vec = json::array();
            for (float f : moodVec(m))
                vec.push_back(f);
            if (!r.hits.empty()) a.push_back({{"key", m.key}, {"title", m.title}, {"vector", vec}});
        }
        return json{{"moods", a}};
    });
    on(s, "GET", "/discover/moods/:key", Access::SignedIn, [this, moodVec](Ctx& c) {
        std::string k = c.req.path_params.at("key");
        ReadLock l(store.mutex);
        for (auto& m : MOODS)
            if (k == m.key) {
                auto r = search.search(moodVec(m), 20, Metric::Cosine, Mode::Exact,
                                       [&](uint32_t x) { return canHear(x, c.user); });
                std::vector<uint32_t> ids;
                for (auto& x : rank(r.hits, c.user, 12, true))
                    ids.push_back(x.song);
                return json{{"key", k}, {"title", m.title}, {"songs", songList(ids, c.user)}};
            }
        throw notFound("That mood");
    });

    // New picks each day: your taste vector, minus songs you know well, nudged by the date.
    auto daily = [this](uint32_t user, size_t n, std::string& basis) {
        std::vector<uint32_t> ids;
        Vec t;
        if (!tasteOf(user, t)) {
            basis = "popular";
            ids = trending(n, user);
            if (ids.empty())
                for (uint32_t i = 1; i <= store.songs.count() && ids.size() < n; i += 3)
                    if (canHear(i, user)) ids.push_back(i);
            return ids;
        }
        basis = "taste";
        std::mt19937 rng(static_cast<uint32_t>(nowMs() / 86400000) * 7919 + user);
        std::uniform_real_distribution<float> d(-0.12f, 0.12f);
        for (float& f : t)
            f = std::min(1.0f, std::max(0.0f, f + d(rng)));
        std::vector<uint32_t> heard(store.songs.count() + 1, 0);
        for (uint32_t p : store.playsByUser.of(user))
            ++heard[store.plays.get(p)->song];
        auto r = search.search(t, n * 3, Metric::Cosine, Mode::Exact, [&](uint32_t x) {
            return canHear(x, user) && heard[x] < 5 && !store.linked(LessLike, user, x);
        });
        for (auto& x : rank(r.hits, user, n, true))
            ids.push_back(x.song);
        return ids;
    };
    on(s, "GET", "/discover/daily", Access::SignedIn, [this, daily](Ctx& c) {
        ReadLock l(store.mutex);
        std::string b;
        auto ids = daily(c.user, 12, b);
        return json{{"basis", b}, {"songs", songList(ids, c.user)}};
    });
    on(s, "GET", "/discover/eras", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        std::vector<uint32_t> dec(300, 0);
        json e = json::array(), g = json::array();
        std::vector<std::string> langs;
        for (uint32_t i = 1; i <= store.songs.count(); ++i)
            if (canHear(i, c.user)) {
                auto& x = *store.songs.get(i);
                if (x.year) ++dec[x.year / 10];
                bool k = x.language.empty();
                for (auto& y : langs)
                    k |= y == x.language;
                if (!k) langs.push_back(x.language);
            }
        for (size_t i = dec.size(); i-- > 0;)
            if (dec[i]) e.push_back({{"from", i * 10}, {"to", i * 10 + 9}, {"songs", dec[i]}});
        for (auto& x : langs)
            g.push_back(x);
        return json{{"eras", e}, {"languages", g}};
    });
    on(s, "GET", "/artists/:id/rabbit-hole", Access::SignedIn, [this](Ctx& c) -> json {
        ReadLock l(store.mutex);
        uint32_t id = c.id();
        if (!store.artists.get(id) || !store.artists.get(id)->active) throw notFound("That artist");
        json a = json::array();
        dfs(
            id, 8, [&](uint32_t x) { return relatedArtists(x, 3); },
            [&](uint32_t x, int depth, uint32_t from) {
                json j = artistJson(x);
                j["depth"] = depth;
                j["from"] = depth ? store.artists.get(from)->name : "";
                for (uint32_t k : store.songsByArtist.of(x))
                    if (canHear(k, c.user)) {
                        j["song"] = songJson(k, c.user);
                        break;
                    }
                a.push_back(j);
                return a.size() < 9;
            });
        return {{"trail", a}};
    });

    on(s, "GET", "/home", Access::SignedIn, [this, daily](Ctx& c) {
        ReadLock l(store.mutex);
        json o;
        std::string b;
        o["daily"] = songList(daily(c.user, 8, b), c.user);
        o["dailyBasis"] = b;
        o["trending"] = songList(trending(8, c.user), c.user);
        std::vector<uint32_t> ids;
        for (uint32_t i = 1; i <= store.songs.count(); ++i)
            if (canHear(i, c.user)) ids.push_back(i);
        sortArray(ids, [&](uint32_t x, uint32_t y) {
            auto &p = *store.songs.get(x), &q = *store.songs.get(y);
            return p.year != q.year ? p.year > q.year : x > y;
        });
        if (ids.size() > 8) ids.resize(8);
        o["newest"] = songList(ids, c.user);
        auto& p = store.playsByUser.of(c.user);
        std::vector<uint32_t> cnt(store.songs.count() + 1, 0), often;
        for (uint32_t x : p)
            ++cnt[store.plays.get(x)->song];
        for (uint32_t i = 1; i < cnt.size(); ++i)
            if (cnt[i] >= 2) often.push_back(i);
        sortArray(often, [&](uint32_t x, uint32_t y) { return cnt[x] > cnt[y] || (cnt[x] == cnt[y] && x < y); });
        if (often.size() > 8) often.resize(8);
        o["often"] = songList(often, c.user);
        o["last"] = nullptr;
        for (size_t i = p.size(); i-- > 0;)
            if (canHear(store.plays.get(p[i])->song, c.user)) {
                o["last"] = songJson(store.plays.get(p[i])->song, c.user);
                break;
            }
        o["artists"] = json::array();
        std::vector<uint32_t> ar;
        for (uint32_t i = 1; i <= store.artists.count(); ++i)
            if (store.artists.get(i)->active && !store.artists.get(i)->owner) ar.push_back(i);
        auto pl = [&](uint32_t a) {
            uint32_t n = 0;
            for (uint32_t x : store.songsByArtist.of(a))
                n += store.playCount[x];
            return n;
        };
        sortArray(ar, [&](uint32_t x, uint32_t y) {
            uint32_t m = pl(x), n = pl(y);
            return m > n || (m == n && x < y);
        });
        for (uint32_t a : ar)
            if (o["artists"].size() < 8) {
                json j = artistJson(a);
                auto& sg = store.songsByArtist.of(a);
                j["art"] = sg.empty() ? json::array() : songJson(sg[0], 0)["vector"];
                o["artists"].push_back(j);
            }
        o["albums"] = json::array();
        for (uint32_t i = 1; i <= store.albums.count() && o["albums"].size() < 8; ++i)
            if (store.albums.get(i)->active && store.albums.get(i)->title != "Uploads")
                o["albums"].push_back(albumJson(i));
        return o;
    });
}
}  // namespace sw

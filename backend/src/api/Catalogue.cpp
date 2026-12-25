#include "api/App.h"

namespace sw {
static bool has(const std::string& hay, const std::string& needle) {
    return lower(hay).find(needle) != std::string::npos;
}
// 3 = starts with it, 2 = a word starts with it, 1 = contains it.
static int textScore(const std::string& name, const std::string& q) {
    std::string n = lower(name);
    size_t p = n.find(q);
    if (p == std::string::npos) return 0;
    if (p == 0) return 3;
    for (; p != std::string::npos; p = n.find(q, p + 1))
        if (n[p - 1] == ' ') return 2;
    return 1;
}

void App::catalogueRoutes(httplib::Server& s) {
    on(s, "GET", "/songs", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        std::string sort = c.q("sort", "new"), lang = c.q("language");
        int genre = c.qInt("genre", 0, 0, 1 << 28), limit = c.qInt("limit", 50, 1, 200),
            offset = c.qInt("offset", 0, 0, 1 << 28), from = c.qInt("from", 0, 0, 9999),
            to = c.qInt("to", 9999, 0, 9999);
        std::vector<uint32_t> ids;
        for (uint32_t i = 1; i <= store.songs.count(); ++i) {
            const Song& x = *store.songs.get(i);
            if (canHear(i, c.user) && (!genre || x.genre == static_cast<uint32_t>(genre)) &&
                (lang.empty() || x.language == lang) && (from == 0 || (x.year >= from && x.year <= to)))
                ids.push_back(i);
        }
        if (sort == "title")
            sortArray(ids, [&](uint32_t a, uint32_t b) {
                std::string x = lower(store.songs.get(a)->title), y = lower(store.songs.get(b)->title);
                return x < y || (x == y && a < b);
            });
        else if (sort == "plays")
            sortArray(ids, [&](uint32_t a, uint32_t b) {
                return store.playCount[a] > store.playCount[b] || (store.playCount[a] == store.playCount[b] && a < b);
            });
        else if (sort == "new")
            sortArray(ids, [&](uint32_t a, uint32_t b) {
                auto &x = *store.songs.get(a), &y = *store.songs.get(b);
                return x.addedMs > y.addedMs || (x.addedMs == y.addedMs && a > b);
            });
        else
            throw badInput("Sort by new, title or plays.");
        size_t total = ids.size();
        std::vector<uint32_t> page;
        for (size_t i = static_cast<size_t>(offset); i < ids.size() && page.size() < static_cast<size_t>(limit); ++i)
            page.push_back(ids[i]);
        return json{{"total", total}, {"songs", songList(page, c.user)}};
    });
    on(s, "GET", "/songs/:id", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        const Song& x = needSong(c.id(), c.user);
        json o = songJson(c.id(), c.user);
        o["description"] = store.text.read(x.description);
        o["attributes"] = json::array();
        if (o["vector"].size() == DIM)
            for (size_t i = 0; i < DIM; ++i)
                o["attributes"].push_back({{"name", ATTRIBUTES[i]}, {"value", o["vector"][i]}});
        if (x.uploader) o["uploader"] = userJson(x.uploader, 0);
        return o;
    });
    on(s, "GET", "/artists", Access::SignedIn, [this](Ctx&) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (uint32_t i = 1; i <= store.artists.count(); ++i)
            if (store.artists.get(i)->active && !store.artists.get(i)->owner) a.push_back(artistJson(i));
        return json{{"artists", a}};
    });
    on(s, "GET", "/artists/:id", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        uint32_t id = c.id();
        auto* a = store.artists.get(id);
        if (!a || !a->active) throw notFound("That artist");
        std::vector<uint32_t> songs = store.songsByArtist.of(id);
        sortArray(songs, [&](uint32_t x, uint32_t y) {
            return store.playCount[x] > store.playCount[y] || (store.playCount[x] == store.playCount[y] && x < y);
        });
        json o = artistJson(id);
        o["songs"] = songList(songs, c.user);
        if (a->owner && o["songs"].empty() && a->owner != c.user) throw notFound("That artist");
        o["albums"] = json::array();
        for (uint32_t x : store.albumsByArtist.of(id))
            if (store.albums.get(x)->active) o["albums"].push_back(albumJson(x));
        o["related"] = json::array();
        for (uint32_t x : relatedArtists(id, 6))
            o["related"].push_back(artistJson(x));
        o["following"] = store.linked(FollowArtist, c.user, id);
        o["followers"] = store.linkedTo(FollowArtist, id).size();
        return o;
    });
    on(s, "GET", "/albums/:id", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        auto* a = store.albums.get(c.id());
        if (!a || !a->active) throw notFound("That album");
        json o = albumJson(c.id());
        o["songs"] = songList(store.songsByAlbum.of(c.id()), c.user);
        if (o["songs"].empty()) throw notFound("That album");
        o["saved"] = store.linked(SaveAlbum, c.user, c.id());
        return o;
    });

    // Genres always list. Depth and "everything under this genre" need the team's tree traversal.
    on(s, "GET", "/genres", Access::SignedIn, [this](Ctx&) {
        ReadLock l(store.mutex);
        json a = json::array();
        auto one = [&](uint32_t id, int depth) {
            auto& g = *store.genres.get(id);
            a.push_back({{"id", id},
                         {"name", g.name},
                         {"parent", g.parent},
                         {"depth", depth},
                         {"songs", store.songsByGenre.of(id).size()}});
        };
#ifdef SW_HAS_GENRETREE
        store.genreTree->preorder(1, [&](uint32_t id, const std::string&, int depth) { one(id, depth); });
        return json{{"tree", true}, {"genres", a}};
#else
        for (uint32_t i = 1; i <= store.genres.count(); ++i) if (!store.songsByGenre.of(i).empty()) one(i, 0);
        return json{{"tree", false}, {"needs", "GenreTree.h"}, {"genres", a}};
#endif
    });
    on(s, "GET", "/genres/:id/songs", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        auto* g = store.genres.get(c.id());
        if (!g) throw notFound("That genre");
        std::vector<uint32_t> ids;
        std::string path = g->name;
        for (uint32_t p = g->parent; p; p = store.genres.get(p)->parent)
            path = store.genres.get(p)->name + " / " + path;
#ifdef SW_HAS_GENRETREE
        store.genreTree->preorder(c.id(), [&](uint32_t id, const std::string&, int) {
            for (uint32_t x : store.songsByGenre.of(id))
                ids.push_back(x);
        });
#else
        ids = store.songsByGenre.of(c.id());
#endif
        return json{{"id", c.id()}, {"name", g->name}, {"path", path}, {"songs", songList(ids, c.user)}};
    });

    on(s, "GET", "/browse", Access::SignedIn, [this]([[maybe_unused]] Ctx& c) -> json {  // A to Z, by first letters
#ifdef SW_HAS_BST
        ReadLock l(store.mutex);
        std::string from = lower(c.q("from")), type = c.q("type", "songs");
        size_t limit = static_cast<size_t>(c.qInt("limit", 40, 1, 100));
        json a = json::array();
        std::string to = from.empty() ? std::string("\xff") : from + "\xff";
        if (type == "artists")
            store.artistNames->range(from, to, [&](const std::string&, uint32_t id) {
                if (store.artists.get(id)->active) a.push_back(artistJson(id));
                return a.size() < limit;
            });
        else
            store.songNames->range(from, to, [&](const std::string&, uint32_t id) {
                if (canHear(id, c.user)) a.push_back(songJson(id, c.user));
                return a.size() < limit;
            });
        return {{"type", type},
                {"from", from},
                {"results", a},
                {"treeHeight", type == "artists" ? store.artistNames->height() : store.songNames->height()}};
#else
        throw NeedsStructure{"binary search tree", "BST.h"};
#endif
    });

    // Name search: plain text matching, and described that way in the interface.
    on(s, "GET", "/search", Access::SignedIn, [this](Ctx& c) {
        std::string q = lower(c.q("q"));
        size_t a = q.find_first_not_of(' ');
        q = a == std::string::npos ? "" : q.substr(a, 80);
        if (q.empty()) throw badInput("Type something to search for.");
        ReadLock l(store.mutex);
        size_t limit = static_cast<size_t>(c.qInt("limit", 8, 1, 50));
        struct M {
            int score;
            uint32_t weight, id;
        };
        auto top = [&](std::vector<M>& v) {
            sortArray(v, [](const M& x, const M& y) {
                return x.score != y.score     ? x.score > y.score
                       : x.weight != y.weight ? x.weight > y.weight
                                              : x.id < y.id;
            });
            if (v.size() > limit) v.resize(limit);
        };
        std::vector<M> so, ar, al, pl, us;
        json o = {{"query", q}};
        json genres = json::array();
        for (uint32_t i = 1; i <= store.songs.count(); ++i)
            if (canHear(i, c.user)) {
                auto& x = *store.songs.get(i);
                int sc = std::max(textScore(x.title, q) * 2, textScore(store.artists.get(x.artist)->name, q));
                if (sc) so.push_back({sc, store.playCount[i], i});
            }
        for (uint32_t i = 1; i <= store.artists.count(); ++i)
            if (store.artists.get(i)->active && !store.artists.get(i)->owner)
                if (int sc = textScore(store.artists.get(i)->name, q)) ar.push_back({sc, 0, i});
        for (uint32_t i = 1; i <= store.albums.count(); ++i)
            if (store.albums.get(i)->active && store.albums.get(i)->title != "Uploads")
                if (int sc = textScore(store.albums.get(i)->title, q)) al.push_back({sc, 0, i});
        for (uint32_t i = 1; i <= store.playlists.count(); ++i)
            if (canSeePlaylist(i, c.user))
                if (int sc = textScore(store.playlists.get(i)->name, q)) pl.push_back({sc, 0, i});
        for (uint32_t i = 1; i <= store.users.count(); ++i) {
            auto& u = *store.users.get(i);
            if (u.active && u.role != 1 && !blocked(i, c.user))
                if (int sc = std::max(textScore(u.username, q), textScore(u.display, q))) us.push_back({sc, 0, i});
        }
        for (uint32_t i = 1; i <= store.genres.count(); ++i)
            if (has(store.genres.get(i)->name, q)) genres.push_back({{"id", i}, {"name", store.genres.get(i)->name}});
        for (auto* v : {&so, &ar, &al, &pl, &us})
            top(*v);
        for (auto* k : {"songs", "artists", "albums", "playlists", "users"})
            o[k] = json::array();
        for (auto& m : so)
            o["songs"].push_back(songJson(m.id, c.user));
        for (auto& m : ar)
            o["artists"].push_back(artistJson(m.id));
        for (auto& m : al)
            o["albums"].push_back(albumJson(m.id));
        for (auto& m : pl)
            o["playlists"].push_back(playlistJson(m.id, c.user));
        for (auto& m : us)
            o["users"].push_back(userJson(m.id, c.user));
        o["genres"] = genres;
        return o;
    });
    on(s, "GET", "/search/suggestions", Access::SignedIn, [this](Ctx& c) {
        std::string q = lower(c.q("q").substr(0, 80));
        ReadLock l(store.mutex);
        json a = json::array();
        auto add = [&](const std::string& t, const char* kind) {
            if (a.size() < 8) {
                for (auto& e : a)
                    if (e["text"] == t) return;
                a.push_back({{"text", t}, {"kind", kind}});
            }
        };
        auto& mine = store.searchesByUser.of(c.user);
        for (size_t i = mine.size(); i-- > 0 && a.size() < 4;) {
            auto& e = *store.searches.get(mine[i]);
            if (e.active && lower(e.query).rfind(q, 0) == 0) add(e.query, "recent");
        }
        if (!q.empty()) {
            for (uint32_t i = 1; i <= store.artists.count(); ++i)
                if (store.artists.get(i)->active && !store.artists.get(i)->owner &&
                    textScore(store.artists.get(i)->name, q) >= 2)
                    add(store.artists.get(i)->name, "artist");
            for (uint32_t i = 1; i <= store.songs.count(); ++i)
                if (canHear(i, c.user) && textScore(store.songs.get(i)->title, q) >= 2)
                    add(store.songs.get(i)->title, "song");
        }
        return json{{"suggestions", a}};
    });
    on(s, "POST", "/search/history", Access::SignedIn, [this](Ctx& c) {
        std::string q = c.str("query", 1, 110, "Search");
        return queue->submit([&] {
            Txn t(store, Event::SearchLog, c.user);
            for (uint32_t i : store.searchesByUser.of(c.user)) {
                SearchEntry e = *store.searches.get(i);
                if (e.active && lower(e.query) == lower(q)) {
                    e.active = 0;
                    t.put(store.searches, i, e);
                }
            }
            SearchEntry e;
            e.user = c.user;
            e.query = q;
            e.atMs = nowMs();
            e.active = 1;
            uint32_t id = t.add(store.searches, e);
            t.onCommit([&, id] { store.searchesByUser.add(c.user, id); });
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "DELETE", "/search/history", Access::SignedIn, [this](Ctx& c) {
        return queue->submit([&] {
            Txn t(store, Event::SearchLog, c.user);
            for (uint32_t i : store.searchesByUser.of(c.user)) {
                SearchEntry e = *store.searches.get(i);
                if (e.active) {
                    e.active = 0;
                    e.query.clear();
                    t.put(store.searches, i, e);
                }
            }
            t.commit();
            return json{{"ok", true}};
        });
    });
}
}  // namespace sw

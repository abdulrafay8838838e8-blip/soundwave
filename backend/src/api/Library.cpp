#include "api/App.h"
#include "storage/HuffmanCompression.h"

namespace sw {

void App::libraryRoutes(httplib::Server& s) {
    on(s, "GET", "/library", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json o;
        auto liked = store.linkedFrom(LikeSong, c.user);
        sortArray(liked, [&](uint32_t a, uint32_t b) {
            auto at = [&](uint32_t x) {
                return store.likes.get(*store.linkRow.find(Store::linkKey(LikeSong, c.user, x)))->atMs;
            };
            uint64_t x = at(a), y = at(b);
            return x > y || (x == y && a > b);
        });
        o["liked"] = songList(liked, c.user);
        o["albums"] = json::array();
        for (uint32_t a : store.linkedFrom(SaveAlbum, c.user))
            o["albums"].push_back(albumJson(a));
        o["artists"] = json::array();
        for (uint32_t a : store.linkedFrom(FollowArtist, c.user))
            o["artists"].push_back(artistJson(a));
        o["uploads"] = json::array();
        for (uint32_t i = 1; i <= store.songs.count(); ++i)
            if (store.songs.get(i)->active && store.songs.get(i)->uploader == c.user)
                o["uploads"].push_back(songJson(i, c.user));
        return o;
    });
    auto toggle = [this, &s](const char* path, uint8_t kind, Event yes, Event no) {
        auto run = [this, kind](Ctx& c, bool onOff, Event ev) {
            uint32_t id = c.id();
            return queue->submit([&] {
                if (kind == LikeSong)
                    needSong(id, c.user);
                else if (kind == SaveAlbum) {
                    auto* a = store.albums.get(id);
                    if (!a || !a->active) throw notFound("That album");
                } else {
                    auto* a = store.artists.get(id);
                    if (!a || !a->active) throw notFound("That artist");
                }
                if (store.linked(kind, c.user, id) != onOff) {
                    Txn t(store, ev, c.user, id);
                    t.setLink(kind, c.user, id, onOff);
                    t.commit();
                }  // repeating it is harmless
                return json{{"ok", true}, {"on", onOff}};
            });
        };
        on(s, "POST", path, Access::SignedIn, [run, yes](Ctx& c) { return run(c, true, yes); });
        on(s, "DELETE", path, Access::SignedIn, [run, no](Ctx& c) { return run(c, false, no); });
    };
    toggle("/library/likes/:id", LikeSong, Event::Like, Event::Unlike);
    toggle("/library/albums/:id", SaveAlbum, Event::AlbumSave, Event::AlbumSave);
    toggle("/artists/:id/follow", FollowArtist, Event::ArtistFollow, Event::ArtistFollow);

    on(s, "GET", "/history", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json a = json::array();
        auto& p = store.playsByUser.of(c.user);
        size_t n = static_cast<size_t>(c.qInt("limit", 50, 1, 200));
        for (size_t i = p.size(); i-- > 0 && a.size() < n;) {
            auto& x = *store.plays.get(p[i]);
            if (canHear(x.song, c.user))
                a.push_back({{"atMs", x.atMs}, {"playedMs", x.playedMs}, {"song", songJson(x.song, c.user)}});
        }
        return json{{"plays", a}, {"total", p.size()}};
    });
    on(s, "POST", "/history", Access::SignedIn,
       [this](Ctx& c) {  // sent by the player after 10 seconds of real listening
           uint32_t song = c.num("songId"), ms = c.num("playedMs");
           return queue->submit([&] {
               const Song& x = needSong(song, c.user);
               if (ms < 5000) throw badInput("A play counts after a few seconds of listening.");
               auto& mine = store.playsByUser.of(c.user);
               if (!mine.empty()) {
                   auto& last = *store.plays.get(mine.back());
                   if (last.song == song && last.atMs + 8000 > nowMs()) return json{{"ok", true}, {"counted", false}};
               }
               Play p;
               p.user = c.user;
               p.song = song;
               p.atMs = nowMs();
               p.playedMs = std::min(ms, x.durationMs * 2);
               Txn t(store, Event::Play, c.user, song);
               uint32_t id = t.add(store.plays, p);
               t.onCommit([this, id] { store.indexPlay(id); });
               t.commit();
               return json{{"ok", true}, {"counted", true}};
           });
       });
    on(s, "GET", "/library/recent", Access::SignedIn, [this]([[maybe_unused]] Ctx& c) -> json {
#ifdef SW_HAS_LINKEDLIST
        ReadLock l(store.mutex);
        std::vector<uint32_t> ids;
        if (auto* r = store.recents.find(c.user)) (*r)->list.forEach([&](uint32_t id) { ids.push_back(id); });
        return {{"songs", songList(ids, c.user)}};
#else
        throw NeedsStructure{"linked list", "LinkedList.h"};
#endif
    });
    on(s, "GET", "/library/timeline", Access::SignedIn,
       [this]([[maybe_unused]] Ctx& c) -> json {  // what was playing between two moments
#ifdef SW_HAS_SKIPLIST
           auto when = [&](const char* k) -> uint64_t {
               try {
                   return std::stoull(c.q(k));
               } catch (...) {
                   throw badInput("Pick a start and an end time.");
               }
           };
           uint64_t from = when("from"), to = when("to");
           if (to < from || to > (1ull << 43)) throw badInput("The end time must be after the start time.");
           ReadLock l(store.mutex);
           json a = json::array();
           if (auto* line = store.timeline.find(c.user))
               (*line)->range(from << 20, (to << 20) | 0xFFFFF, [&](uint64_t, uint32_t id) {
                   auto& p = *store.plays.get(id);
                   if (canHear(p.song, c.user)) a.push_back({{"atMs", p.atMs}, {"song", songJson(p.song, c.user)}});
                   return a.size() < 200;
               });
           return {{"plays", a}};
#else
        throw NeedsStructure{"skip list", "SkipList.h"};
#endif
       });
    on(s, "GET", "/library/stats", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        int days = c.qInt("days", 30, 1, 3650);
        uint64_t since = nowMs() - uint64_t(days) * 86400000, total = 0;
        size_t n = 0;
        std::vector<uint32_t> song(store.songs.count() + 1, 0), artist(store.artists.count() + 1, 0),
            genre(store.genres.count() + 1, 0);
        for (uint32_t id : store.playsByUser.of(c.user)) {
            auto& p = *store.plays.get(id);
            if (p.atMs < since) continue;
            ++n;
            total += p.playedMs;
            ++song[p.song];
            ++artist[store.songs.get(p.song)->artist];
            ++genre[store.songs.get(p.song)->genre];
        }
        auto top = [](const std::vector<uint32_t>& v, size_t k) {
            std::vector<uint32_t> i;
            for (uint32_t x = 1; x < v.size(); ++x)
                if (v[x]) i.push_back(x);
            sortArray(i, [&](uint32_t a, uint32_t b) { return v[a] > v[b] || (v[a] == v[b] && a < b); });
            if (i.size() > k) i.resize(k);
            return i;
        };
        json o = {{"days", days}, {"plays", n}, {"listenedMs", total}};
        o["songs"] = json::array();
        o["artists"] = json::array();
        o["genres"] = json::array();
        for (uint32_t i : top(song, 5))
            if (canHear(i, c.user)) o["songs"].push_back({{"count", song[i]}, {"song", songJson(i, c.user)}});
        for (uint32_t i : top(artist, 5))
            o["artists"].push_back({{"count", artist[i]}, {"artist", artistJson(i)}});
        for (uint32_t i : top(genre, 5))
            o["genres"].push_back({{"count", genre[i]}, {"name", store.genres.get(i)->name}});
        return o;
    });

    // Snapshots: your whole listening history, Huffman-compressed into compressed_archive.bin.
    on(s, "GET", "/library/snapshots", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (uint32_t id : store.archivesByUser.of(c.user)) {
            auto& x = *store.archives.get(id);
            a.push_back({{"id", id},
                         {"atMs", x.atMs},
                         {"plays", x.plays},
                         {"originalBytes", x.originalSize},
                         {"compressedBytes", x.data.length}});
        }
        return json{{"snapshots", a}};
    });
    on(s, "POST", "/library/snapshots", Access::SignedIn, [this](Ctx& c) {
        ByteWriter w;
        uint32_t n = 0;
        {
            ReadLock l(store.mutex);
            for (uint32_t id : store.playsByUser.of(c.user)) {
                auto& p = *store.plays.get(id);
                w.u32(p.song);
                w.u64(p.atMs);
                w.u32(p.playedMs);
                ++n;
            }
        }
        if (!n) throw badInput("Listen to something first, then you can save a snapshot of your history.");
        Packed z = packBytes(w.out);
        return queue->submit([&] {
            Txn t(store, Event::Archive, c.user);
            ArchiveEntry a;
            a.user = c.user;
            a.atMs = nowMs();
            a.data = t.archive(z.data);
            a.originalSize = z.originalSize;
            a.originalCrc = z.originalCrc;
            a.plays = n;
            uint32_t id = t.add(store.archives, a);
            t.onCommit([&, id] { store.archivesByUser.add(c.user, id); });
            t.commit();
            return json{
                {"id", id}, {"plays", n}, {"originalBytes", z.originalSize}, {"compressedBytes", z.data.size()}};
        });
    });
    on(s, "GET", "/library/snapshots/:id", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        auto* a = store.archives.get(c.id());
        if (!a || a->user != c.user) throw notFound("That snapshot");
        std::string z = store.archiveData.read(a->data);
        Blob raw = unpackBytes(Blob(z.begin(), z.end()), a->originalSize, a->originalCrc);
        ByteReader r(raw);
        json plays = json::array();
        std::vector<json> all;
        while (r.remaining()) {
            uint32_t song = r.u32();
            uint64_t at = r.u64();
            r.u32();
            if (canHear(song, c.user)) all.push_back({{"atMs", at}, {"song", songJson(song, c.user)}});
        }
        for (size_t i = all.size(); i-- > 0 && plays.size() < 200;)
            plays.push_back(all[i]);
        return json{{"id", c.id()},
                    {"atMs", a->atMs},
                    {"plays", plays},
                    {"total", a->plays},
                    {"originalBytes", a->originalSize},
                    {"compressedBytes", a->data.length}};
    });
}
}  // namespace sw

#include "api/App.h"

namespace sw {
void App::playlistRoutes(httplib::Server& s) {
    auto need = [this](uint32_t id, uint32_t user, bool edit) -> Playlist {
        if (!canSeePlaylist(id, user)) throw notFound("That playlist");
        if (edit && !canEditPlaylist(id, user))
            throw forbidden("Only the owner and invited editors can change this playlist.");
        return *store.playlists.get(id);
    };
    [[maybe_unused]] auto remember = [this](uint32_t playlist, PlaylistChange change) {
        (void)playlist;
        (void)change;
        (void)this;
#ifdef SW_HAS_STACK
        auto* st = store.undo.find(playlist);
        if (!st) {
            store.undo.insert(playlist, std::make_shared<Stack<PlaylistChange>>());
            st = store.undo.find(playlist);
        }
        (*st)->push(change);
#endif
    };

    on(s, "GET", "/playlists", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json mine = json::array(), shared = json::array(), pub = json::array();
        for (uint32_t i : store.playlistsByOwner.of(c.user))
            if (store.playlists.get(i)->active) mine.push_back(playlistJson(i, c.user));
        for (uint32_t i : store.linkedFrom(PlaylistEditor, c.user))
            if (canSeePlaylist(i, c.user)) shared.push_back(playlistJson(i, c.user));
        for (uint32_t i = static_cast<uint32_t>(store.playlists.count()); i >= 1 && pub.size() < 20; --i) {
            auto& p = *store.playlists.get(i);
            if (p.active && p.isPublic && p.owner != c.user && canSeePlaylist(i, c.user) &&
                canSeeProfile(p.owner, c.user) && !store.users.get(p.owner)->simulated)
                pub.push_back(playlistJson(i, c.user));
        }
        return json{{"mine", mine}, {"shared", shared}, {"public", pub}};
    });
    on(s, "POST", "/playlists", Access::SignedIn, [this](Ctx& c) {
        Playlist p;
        p.name = c.str("name", 1, 60, "Playlist name");
        p.description = c.str("description", 0, 150, "Description");
        p.owner = c.user;
        p.active = 1;
        p.isPublic = c.flag("public", false);
        p.collaborative = c.flag("collaborative", false);
        p.createdMs = p.updatedMs = nowMs();
        return queue->submit([&] {
            Txn t(store, Event::PlaylistCreate, c.user, 0, 0, "created the playlist");
            json left = spend(t, c.user, Limit::PlaylistEdits);
            uint32_t id = t.add(store.playlists, p);
            t.subject(id);
            t.onCommit([&, id] { store.playlistsByOwner.add(c.user, id); });
            t.commit();
            json o = playlistJson(id, c.user);
            o["allowance"] = left;
            return o;
        });
    });
    on(s, "GET", "/playlists/:id", Access::SignedIn, [this, need](Ctx& c) {
        ReadLock l(store.mutex);
        uint32_t id = c.id();
        need(id, c.user, false);
        json o = playlistJson(id, c.user);
        std::vector<uint32_t> rows;
        auto songs = playlistSongs(id, &rows);
        o["items"] = json::array();
        for (size_t i = 0; i < rows.size(); ++i) {
            auto& it = *store.items.get(rows[i]);
            if (canHear(songs[i], c.user))
                o["items"].push_back(
                    {{"itemId", rows[i]},
                     {"song", songJson(songs[i], c.user)},
                     {"addedBy", {{"id", it.addedBy}, {"display", store.users.get(it.addedBy)->display}}},
                     {"addedMs", it.addedMs}});
        }
        o["editors"] = json::array();
        for (uint32_t u : store.linkedTo(PlaylistEditor, id))
            o["editors"].push_back(userJson(u, 0));
#ifdef SW_HAS_STACK
        auto* st = store.undo.find(id);
        o["undoAvailable"] = st && !(*st)->empty();
        o["undoWhat"] = st && !(*st)->empty() ? (*st)->top().what : "";
#else
        o["undoAvailable"] = false; o["undoNeeds"] = "Stack.h";
#endif
        return o;
    });
    on(s, "PUT", "/playlists/:id", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            if (p.owner != c.user) throw forbidden("Only the owner can change a playlist's details.");
            if (c.body.contains("name")) p.name = c.str("name", 1, 60, "Playlist name");
            if (c.body.contains("description")) p.description = c.str("description", 0, 150, "Description");
            p.isPublic = c.flag("public", p.isPublic);
            p.collaborative = c.flag("collaborative", p.collaborative);
            p.updatedMs = nowMs();
            Txn t(store, Event::PlaylistEdit, c.user, id, 0, "changed the details");
            spend(t, c.user, Limit::PlaylistEdits);
            t.put(store.playlists, id, p);
            t.commit();
            return playlistJson(id, c.user);
        });
    });
    on(s, "DELETE", "/playlists/:id", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            if (p.owner != c.user) throw forbidden("Only the owner can delete a playlist.");
            p.active = 0;
            Txn t(store, Event::PlaylistDelete, c.user, id, 0, "deleted the playlist");
            t.put(store.playlists, id, p);
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "POST", "/playlists/:id/songs", Access::SignedIn, [this, need, remember](Ctx& c) {
        uint32_t id = c.id(), song = c.num("songId");
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            const Song& x = needSong(song, c.user);
            std::vector<uint32_t> rows;
            auto songs = playlistSongs(id, &rows);
            if (songs.size() >= static_cast<size_t>(store.config[MaxPlaylistSongs]))
                throw ApiError(409, "playlist_full",
                               "This playlist is full (" + std::to_string(store.config[MaxPlaylistSongs]) + " songs).");
            for (uint32_t k : songs)
                if (k == song) throw ApiError(409, "duplicate", "\"" + x.title + "\" is already in this playlist.");
            PlaylistItem it;
            it.playlist = id;
            it.song = song;
            it.addedBy = c.user;
            it.addedMs = nowMs();
            it.active = 1;
            it.position = rows.empty() ? 1 : store.items.get(rows.back())->position + 1;
            Txn t(store, Event::PlaylistAdd, c.user, id, song, "added \"" + x.title + "\"");
            json left = spend(t, c.user, Limit::PlaylistEdits);
            uint32_t row = t.add(store.items, it);
            p.updatedMs = nowMs();
            t.put(store.playlists, id, p);
            t.onCommit([&, row] {
                store.itemsByPlaylist.add(id, row);
                PlaylistItem gone = it;
                gone.active = 0;
                remember(id, {"added \"" + x.title + "\"", {{row, gone}}});
            });
            t.commit();
            return json{{"ok", true}, {"itemId", row}, {"allowance", left}};
        });
    });
    on(s, "DELETE", "/playlists/:id/songs/:songId", Access::SignedIn, [this, need, remember](Ctx& c) {
        uint32_t id = c.id(), song = c.id("songId");
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            std::vector<uint32_t> rows;
            auto songs = playlistSongs(id, &rows);
            uint32_t row = 0;
            for (size_t i = 0; i < songs.size(); ++i)
                if (songs[i] == song) row = rows[i];
            if (!row) throw notFound("That song in this playlist");
            std::string title = store.songs.get(song)->title;
            PlaylistItem was = *store.items.get(row), it = was;
            it.active = 0;
            Txn t(store, Event::PlaylistRemove, c.user, id, song, "removed \"" + title + "\"");
            spend(t, c.user, Limit::PlaylistEdits);
            t.put(store.items, row, it);
            p.updatedMs = nowMs();
            t.put(store.playlists, id, p);
            t.onCommit([&] { remember(id, {"removed \"" + title + "\"", {{row, was}}}); });
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "PUT", "/playlists/:id/order", Access::SignedIn, [this, need, remember](Ctx& c) {
        uint32_t id = c.id();
        if (!c.body.contains("items") || !c.body["items"].is_array())
            throw badInput("Send the new order as a list of items.");
        std::vector<uint32_t> want;
        for (auto& x : c.body["items"]) {
            if (!x.is_number_unsigned()) throw badInput("Send the new order as a list of items.");
            want.push_back(x.get<uint32_t>());
        }
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            std::vector<uint32_t> rows;
            playlistSongs(id, &rows);
            auto a = rows, b = want;
            auto up = [](uint32_t x, uint32_t y) {
                return x < y;
            };
            sortArray(a, up);
            sortArray(b, up);
            if (a != b)
                throw ApiError(409, "changed",
                               "Someone else just changed this playlist. It has been refreshed; try the move again.");
            PlaylistChange ch;
            ch.what = "reordered the songs";
            Txn t(store, Event::PlaylistReorder, c.user, id, 0, ch.what);
            spend(t, c.user, Limit::PlaylistEdits);
            for (size_t i = 0; i < want.size(); ++i) {
                PlaylistItem it = *store.items.get(want[i]);
                if (it.position == i + 1) continue;
                ch.before.push_back({want[i], it});
                it.position = static_cast<uint32_t>(i) + 1;
                t.put(store.items, want[i], it);
            }
            if (ch.before.empty()) return json{{"ok", true}};
            p.updatedMs = nowMs();
            t.put(store.playlists, id, p);
            t.onCommit([&] { remember(id, ch); });
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "POST", "/playlists/:id/undo", Access::SignedIn, [this, need]([[maybe_unused]] Ctx& c) -> json {
#ifdef SW_HAS_STACK
        uint32_t id = c.id();
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            auto* st = store.undo.find(id);
            if (!st || (*st)->empty()) throw ApiError(409, "nothing_to_undo", "There is nothing to undo.");
            PlaylistChange ch = (*st)->top();
            Txn t(store, Event::PlaylistUndo, c.user, id, 0, "undid: " + ch.what);
            spend(t, c.user, Limit::PlaylistEdits);
            for (auto& b : ch.before)
                t.put(store.items, b.first, b.second);
            p.updatedMs = nowMs();
            t.put(store.playlists, id, p);
            t.onCommit([&] { (*st)->pop(); });
            t.commit();
            return json{{"ok", true}, {"undid", ch.what}};
        });
#else
        throw NeedsStructure{"stack", "Stack.h"};
#endif
    });
    on(s, "GET", "/playlists/:id/history", Access::SignedIn,
       [this, need](Ctx& c) {  // read straight from activity_log.bin through its offset table
           std::vector<uint64_t> at;
           uint32_t id = c.id();
           {
               ReadLock l(store.mutex);
               need(id, c.user, false);
               if (!canEditPlaylist(id, c.user)) throw forbidden("Only editors can see the change history.");
               auto& ev = store.eventsByPlaylist.of(id);
               for (size_t i = ev.size(); i-- > 0 && at.size() < 50;)
                   at.push_back(store.eventAt[ev[i]]);
           }
           json a = json::array();
           std::vector<JournalEntry> es;
           for (uint64_t o : at) {
               JournalEntry e;
               if (store.journal.readAt(o, e)) es.push_back(std::move(e));
           }
           ReadLock l(store.mutex);
           for (auto& e : es)
               a.push_back({{"atMs", e.timeMs}, {"who", store.users.get(e.actor)->display}, {"what", e.note}});
           return json{{"events", a}};
       });
    on(s, "POST", "/playlists/:id/editors", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id();
        std::string name = lower(c.str("username", 1, 24, "Username"));
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            if (p.owner != c.user) throw forbidden("Only the owner can invite editors.");
            auto* u = store.userByName.find(name);
            if (!u || blocked(*u, c.user)) throw notFound("Someone called @" + name);
            if (*u == c.user) throw badInput("You already own this playlist.");
            Txn t(store, Event::PlaylistInvite, c.user, id, *u, "invited @" + name);
            if (!p.collaborative) {
                p.collaborative = 1;
                t.put(store.playlists, id, p);
            }
            t.setLink(PlaylistEditor, *u, id, true);
            t.commit();
            return userJson(*u, c.user);
        });
    });
    on(s, "DELETE", "/playlists/:id/editors/:userId", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id(), u = c.id("userId");
        return queue->submit([&] {
            Playlist p = need(id, c.user, true);
            if (p.owner != c.user && u != c.user) throw forbidden("Only the owner can remove editors.");
            if (!store.linked(PlaylistEditor, u, id)) throw notFound("That editor");
            Txn t(store, Event::PlaylistInvite, c.user, id, u, "removed @" + store.users.get(u)->username);
            t.setLink(PlaylistEditor, u, id, false);
            t.commit();
            return json{{"ok", true}};
        });
    });
}
}  // namespace sw

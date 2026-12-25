#include "api/App.h"

namespace sw {
void App::socialRoutes(httplib::Server& s) {
    on(s, "GET", "/users/:id", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        uint32_t id = c.id();
        const User& u = needUser(id, c.user);
        json o = userJson(id, c.user);
        bool see = canSeeProfile(id, c.user);
        o["visible"] = see;
        o["followers"] = store.linkedTo(FollowUser, id).size();
        o["followingCount"] = store.linkedFrom(FollowUser, id).size();
        o["playlists"] = json::array();
        o["recent"] = json::array();
        o["activityVisible"] = false;
        if (!see) return o;
        o["bio"] = u.bio;
        for (uint32_t p : store.playlistsByOwner.of(id))
            if (canSeePlaylist(p, c.user)) o["playlists"].push_back(playlistJson(p, c.user));
        if (canSeeActivity(id, c.user)) {
            o["activityVisible"] = true;
            auto& p = store.playsByUser.of(id);
            for (size_t i = p.size(); i-- > 0 && o["recent"].size() < 8;)
                if (canHear(store.plays.get(p[i])->song, c.user))
                    o["recent"].push_back({{"atMs", store.plays.get(p[i])->atMs},
                                           {"song", songJson(store.plays.get(p[i])->song, c.user)}});
        }
        return o;
    });
    auto people = [this](Ctx& c, bool followers) {
        ReadLock l(store.mutex);
        needUser(c.id(), c.user);
        if (!canSeeProfile(c.id(), c.user)) throw forbidden("This profile is private.");
        json a = json::array();
        for (uint32_t u : followers ? store.linkedTo(FollowUser, c.id()) : store.linkedFrom(FollowUser, c.id()))
            if (store.users.get(u)->active && !blocked(u, c.user)) a.push_back(userJson(u, c.user));
        return json{{"users", a}};
    };
    on(s, "GET", "/users/:id/followers", Access::SignedIn, [people](Ctx& c) { return people(c, true); });
    on(s, "GET", "/users/:id/following", Access::SignedIn, [people](Ctx& c) { return people(c, false); });
    auto follow = [this](Ctx& c, bool yes) {
        uint32_t id = c.id();
        if (id == c.user) throw badInput("You can't follow yourself.");
        return queue->submit([&] {
            needUser(id, c.user);
            if (store.linked(FollowUser, c.user, id) != yes) {
                Txn t(store, yes ? Event::Follow : Event::Unfollow, c.user, id);
                t.setLink(FollowUser, c.user, id, yes);
                t.commit();
            }
            return json{{"ok", true}, {"on", yes}};
        });
    };
    on(s, "POST", "/users/:id/follow", Access::SignedIn, [follow](Ctx& c) { return follow(c, true); });
    on(s, "DELETE", "/users/:id/follow", Access::SignedIn, [follow](Ctx& c) { return follow(c, false); });
    on(s, "POST", "/users/:id/block", Access::SignedIn, [this](Ctx& c) {
        uint32_t id = c.id();
        if (id == c.user) throw badInput("You can't block yourself.");
        return queue->submit([&] {
            auto* u = store.users.get(id);
            if (!u || !u->active) throw notFound("That person");
            if (u->role == 1) throw forbidden("Admins can't be blocked.");
            Txn t(store, Event::Block, c.user, id);
            t.setLink(BlockUser, c.user, id, true);
            t.setLink(FollowUser, c.user, id, false);
            t.setLink(FollowUser, id, c.user, false);
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "DELETE", "/users/:id/block", Access::SignedIn, [this](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            Txn t(store, Event::Unblock, c.user, id);
            t.setLink(BlockUser, c.user, id, false);
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "GET", "/blocks", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (uint32_t u : store.linkedFrom(BlockUser, c.user))
            if (store.users.get(u)->active) a.push_back(userJson(u, 0));
        return json{{"users", a}};
    });
    on(s, "POST", "/users/:id/report", Access::SignedIn, [this](Ctx& c) {
        uint32_t id = c.id();
        Report r;
        r.reporter = c.user;
        r.target = id;
        r.reason = c.str("reason", 3, 190, "Reason");
        r.atMs = nowMs();
        r.state = 1;
        if (id == c.user) throw badInput("You can't report yourself.");
        return queue->submit([&] {
            auto* u = store.users.get(id);
            if (!u || !u->active) throw notFound("That person");
            for (auto& x : store.reports.rows())
                if (x.reporter == c.user && x.target == id && x.state == 1)
                    throw ApiError(409, "duplicate", "You've already reported this person. An admin will look at it.");
            Txn t(store, Event::Report, c.user, id);
            t.add(store.reports, r);
            t.commit();
            return json{{"ok", true}};
        });
    });

    on(s, "GET", "/feed", Access::SignedIn, [this](Ctx& c) {  // what people you follow are playing and liking
        ReadLock l(store.mutex);
        struct E {
            uint64_t at;
            uint32_t user, song;
            const char* what;
        };
        std::vector<E> all;
        for (uint32_t u : store.linkedFrom(FollowUser, c.user)) {
            if (!store.users.get(u)->active || !canSeeActivity(u, c.user)) continue;
            auto& p = store.playsByUser.of(u);
            for (size_t i = p.size(), n = 0; i-- > 0 && n < 10; ++n)
                all.push_back({store.plays.get(p[i])->atMs, u, store.plays.get(p[i])->song, "played"});
            auto& k = store.linksFrom.of(Store::sideKey(LikeSong, u));
            for (size_t i = k.size(), n = 0; i-- > 0 && n < 10; ++n) {
                auto& x = *store.likes.get(k[i]);
                if (x.active) all.push_back({x.atMs, u, x.to, "liked"});
            }
        }
        sortArray(all, [](const E& a, const E& b) {
            return a.at != b.at ? a.at > b.at : a.user != b.user ? a.user < b.user : a.song < b.song;
        });
        json a = json::array();
        for (auto& e : all)
            if (a.size() < 40 && canHear(e.song, c.user))
                a.push_back({{"atMs", e.at},
                             {"what", e.what},
                             {"user", userJson(e.user, 0)},
                             {"song", songJson(e.song, c.user)}});
        return json{{"events", a}};
    });
    on(s, "GET", "/friends/suggestions", Access::SignedIn, [this]([[maybe_unused]] Ctx& c) -> json {
#ifdef SW_HAS_BFS
        ReadLock l(store.mutex);
        json a = json::array();
        bfs(
            c.user, 3, [&](uint32_t u) { return store.linkedFrom(FollowUser, u); },
            [&](uint32_t u, int depth, uint32_t via) {
                if (depth >= 2 && u != c.user && store.users.get(u)->active && !blocked(u, c.user) &&
                    !store.linked(FollowUser, c.user, u)) {
                    json x = userJson(u, c.user);
                    x["steps"] = depth;
                    x["via"] = store.users.get(via)->display;
                    a.push_back(x);
                }
                return a.size() < 20;
            });
        return {{"users", a}};
#else
        throw NeedsStructure{"breadth-first search", "BFS.h"};
#endif
    });
    on(s, "GET", "/friends/path/:id", Access::SignedIn,
       [this]([[maybe_unused]] Ctx& c) -> json {  // shortest chain of follows between two people
#ifdef SW_HAS_BFS
           ReadLock l(store.mutex);
           uint32_t goal = c.id();
           needUser(goal, c.user);
           HashTable<uint32_t, uint32_t> from;
           bool found = false;
           bfs(
               c.user, 6, [&](uint32_t u) { return store.linkedFrom(FollowUser, u); },
               [&](uint32_t u, int, uint32_t via) {
                   from.insert(u, via);
                   found = u == goal;
                   return !found;
               });
           json path = json::array();
           if (found) {
               std::vector<uint32_t> p{goal};
               while (p.back() != c.user)
                   p.push_back(*from.find(p.back()));
               for (size_t i = p.size(); i-- > 0;)
                   path.push_back(userJson(p[i], 0));
           }
           return {{"found", found}, {"path", path}};
#else
        throw NeedsStructure{"breadth-first search", "BFS.h"};
#endif
       });
}
}  // namespace sw

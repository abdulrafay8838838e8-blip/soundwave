#include "api/App.h"

namespace sw {
static uint32_t memberRow(const Store& s, uint32_t conv, uint32_t user) {
    for (uint32_t m : s.membersByConv.of(conv))
        if (s.members.get(m)->user == user) return m;
    return 0;
}

void App::messageRoutes(httplib::Server& s) {
    // Everything below starts here: no membership, no conversation. The reply is 404 either way.
    auto need = [this](uint32_t conv, uint32_t user, bool joined) -> uint32_t {
        auto* c = store.conversations.get(conv);
        uint32_t m = c && c->active ? memberRow(store, conv, user) : 0;
        if (!m || store.members.get(m)->state == 2 || (joined && store.members.get(m)->state != 1))
            throw notFound("That conversation");
        return m;
    };
    auto view = [this](uint32_t id, uint32_t user) {
        const Conversation& c = *store.conversations.get(id);
        json o = {{"id", id}, {"group", c.group == 1}, {"lastMs", c.lastMs}}, people = json::array();
        std::string title = c.title;
        const Member* me = nullptr;
        bool waiting = false;
        for (uint32_t m : store.membersByConv.of(id)) {
            auto& x = *store.members.get(m);
            if (x.user == user) me = &x;
            if (x.state == 2) {
                if (!c.group && x.user != user) waiting = true;
                if (c.group || x.user != user) {
                    if (c.group) continue;
                }
            }
            json u = userJson(x.user, 0);
            u["joined"] = x.state == 1;
            u["groupAdmin"] = x.admin == 1;
            people.push_back(u);
            if (!c.group && x.user != user) {
                title = store.users.get(x.user)->display;
                if (x.state == 0) waiting = true;
            }
        }
        o["title"] = title;
        o["members"] = people;
        o["waiting"] = waiting;
        int unread = 0;
        auto& ms = store.messagesByConv.of(id);
        o["last"] = nullptr;
        for (size_t i = ms.size(); i-- > 0;) {
            auto& m = *store.messages.get(ms[i]);
            if (ms[i] <= me->clearedUpTo) break;
            if (o["last"].is_null())
                o["last"] = {{"text", m.kind == SongCard       ? "Shared a song"
                                      : m.kind == PlaylistCard ? "Shared a playlist"
                                                               : store.text.read(m.body)},
                             {"from", store.users.get(m.sender)->display},
                             {"atMs", m.atMs}};
            if (ms[i] <= me->lastRead) break;
            if (m.sender != user) ++unread;
        }
        o["unread"] = unread;
        o["admin"] = me->admin == 1;
        return o;
    };
    auto pendingFor = [this](uint32_t user) {
        std::vector<uint32_t> r;
        for (uint32_t q : store.requestsTo.of(user)) {
            auto& x = *store.requests.get(q);
            if (x.state == 1 && store.users.get(x.from)->active && !blocked(x.from, user)) r.push_back(q);
        }
        return r;
    };
    auto addMember = [this](Txn& t, uint32_t conv, uint32_t user, uint8_t state, uint8_t admin) {
        if (uint32_t row = memberRow(store, conv, user)) {
            Member m = *store.members.get(row);
            m.state = state;
            t.put(store.members, row, m);
            return;
        }
        Member m;
        m.conversation = conv;
        m.user = user;
        m.state = state;
        m.admin = admin;
        uint32_t id = t.add(store.members, m);
        t.onCommit([this, id, conv, user] {
            store.membersByConv.add(conv, id);
            store.membersByUser.add(user, id);
        });
    };
    auto ask = [this](Txn& t, uint32_t conv, uint32_t from, uint32_t to) {
        Request r;
        r.conversation = conv;
        r.from = from;
        r.to = to;
        r.atMs = nowMs();
        r.state = 1;
        uint32_t id = t.add(store.requests, r);
        t.onCommit([this, id, to] { store.requestsTo.add(to, id); });
    };
    auto post = [this](Txn& t, uint32_t conv, uint32_t sender, uint8_t kind, uint32_t ref, const std::string& text) {
        Message m;
        m.conversation = conv;
        m.sender = sender;
        m.kind = kind;
        m.ref = ref;
        m.body = t.text(text);
        m.atMs = nowMs();
        m.active = 1;
        uint32_t id = t.add(store.messages, m);
        Conversation c = *store.conversations.get(conv);
        c.lastMs = m.atMs;
        t.put(store.conversations, conv, c);
        t.onCommit([this, id, conv] { store.messagesByConv.add(conv, id); });
        return id;
    };
    struct Draft {
        uint8_t kind;
        uint32_t ref;
        std::string text;
    };
    auto draft = [](Ctx& c, const char* key) {
        Draft d{TextMsg, 0, ""};
        if (c.body.contains("songId"))
            d = {SongCard, c.num("songId"), c.str(key, 0, 1000, "Message")};
        else if (c.body.contains("playlistId"))
            d = {PlaylistCard, c.num("playlistId"), c.str(key, 0, 1000, "Message")};
        else
            d.text = c.str(key, 1, 1000, "Message");
        return d;
    };
    auto checkCard = [this](const Draft& d, uint32_t user) {
        if (d.kind == SongCard) {
            needSong(d.ref, user);
            if (store.songs.get(d.ref)->visibility != Public) throw badInput("Private uploads can't be shared.");
        }
        if (d.kind == PlaylistCard && !canSeePlaylist(d.ref, user)) throw notFound("That playlist");
    };

    on(s, "GET", "/sync", Access::SignedIn, [this, view, pendingFor](Ctx& c) {  // the 3-second poll: badges only
        ReadLock l(store.mutex);
        int unread = 0;
        for (uint32_t m : store.membersByUser.of(c.user))
            if (store.members.get(m)->state == 1)
                unread += view(store.members.get(m)->conversation, c.user)["unread"].get<int>();
        return json{{"unread", unread},
                    {"requests", pendingFor(c.user).size()},
                    {"mode", store.config[AppMode]},
                    {"nowMs", nowMs()}};
    });
    on(s, "GET", "/messages/conversations", Access::SignedIn, [this, view, pendingFor](Ctx& c) {
        ReadLock l(store.mutex);
        std::vector<uint32_t> ids;
        for (uint32_t m : store.membersByUser.of(c.user)) {
            auto& x = *store.members.get(m);
            auto& ms = store.messagesByConv.of(x.conversation);
            bool cleared = x.clearedUpTo && (ms.empty() || ms.back() <= x.clearedUpTo);
            if (x.state == 1 && !cleared) ids.push_back(x.conversation);
        }
        sortArray(ids, [&](uint32_t a, uint32_t b) {
            uint64_t x = store.conversations.get(a)->lastMs, y = store.conversations.get(b)->lastMs;
            return x > y || (x == y && a > b);
        });
        json a = json::array(), r = json::array();
        for (uint32_t i : ids)
            a.push_back(view(i, c.user));
        for (uint32_t q : pendingFor(c.user)) {
            auto& x = *store.requests.get(q);
            auto& ms = store.messagesByConv.of(x.conversation);
            auto& cv = *store.conversations.get(x.conversation);
            r.push_back(
                {{"id", q},
                 {"from", userJson(x.from, c.user)},
                 {"atMs", x.atMs},
                 {"group", cv.group ? cv.title : ""},
                 {"preview", !cv.group && !ms.empty() ? store.text.read(store.messages.get(ms[0])->body) : ""}});
        }
        return json{{"conversations", a}, {"requests", r}};
    });
    on(s, "POST", "/messages/conversations", Access::SignedIn, [=](Ctx& c) {
        if (!c.body.contains("members") || !c.body["members"].is_array() || c.body["members"].empty() ||
            c.body["members"].size() > 30)
            throw badInput("Choose who to message (up to 30 people).");
        std::vector<std::string> names;
        for (auto& x : c.body["members"]) {
            if (!x.is_string()) throw badInput("Members must be usernames.");
            names.push_back(lower(x.get<std::string>()));
        }
        std::string title = c.str("title", 0, 60, "Group name");
        bool group = c.flag("group", names.size() > 1);
        if (group && title.empty()) throw badInput("Give the group a name.");
        Draft d{TextMsg, 0, ""};
        if (!group) d = draft(c, "text");
        return queue->submit([&] {
            std::vector<uint32_t> to;
            for (auto& n : names) {
                auto* u = store.userByName.find(n);
                if (!u || blocked(*u, c.user)) throw notFound("Someone called @" + n);
                if (*u == c.user) throw badInput("You can't message yourself.");
                bool dup = false;
                for (uint32_t k : to)
                    dup |= k == *u;
                if (!dup) to.push_back(*u);
            }
            if (!group) {  // reuse the existing chat with this person
                checkCard(d, c.user);
                for (uint32_t m : store.membersByUser.of(c.user)) {
                    uint32_t cv = store.members.get(m)->conversation;
                    if (store.conversations.get(cv)->group) continue;
                    uint32_t o = memberRow(store, cv, to[0]);
                    if (!o) continue;
                    if (store.members.get(m)->state != 1)
                        throw ApiError(409, "request_waiting",
                                       "This person has already written to you. Accept their request to reply.");
                    if (store.members.get(o)->state != 1)
                        throw ApiError(409, "request_waiting", "They haven't accepted your message request yet.");
                    Txn t(store, Event::Message, c.user, cv, to[0]);
                    json left = spend(t, c.user, Limit::Messages);
                    post(t, cv, c.user, d.kind, d.ref, d.text);
                    t.commit();
                    return json{{"id", cv}, {"pending", false}, {"allowance", left}};
                }
            }
            Txn t(store, Event::ConversationCreate, c.user, 0, group ? 0 : to[0]);
            json left = spend(t, c.user, Limit::Messages);
            Conversation cv;
            cv.title = title;
            cv.group = group;
            cv.creator = c.user;
            cv.createdMs = cv.lastMs = nowMs();
            cv.active = 1;
            uint32_t id = t.add(store.conversations, cv);
            t.subject(id);
            addMember(t, id, c.user, 1, 1);
            bool pending = false;
            for (uint32_t u : to) {
                bool knows = store.linked(FollowUser, u, c.user);
                addMember(t, id, u, knows ? 1 : 0, 0);
                if (!knows) {
                    ask(t, id, c.user, u);
                    pending = true;
                }
            }  // people who follow you skip the request
            if (group)
                post(t, id, c.user, SystemMsg, 0, "created the group");
            else
                post(t, id, c.user, d.kind, d.ref, d.text);
            t.commit();
            return json{{"id", id}, {"pending", pending}, {"allowance", left}};
        });
    });
    on(s, "GET", "/messages/conversations/:id", Access::SignedIn, [this, need, view](Ctx& c) {
        uint32_t id = c.id();
        ReadLock l(store.mutex);
        uint32_t row = need(id, c.user, true);
        auto& me = *store.members.get(row);
        json o = view(id, c.user), a = json::array();
        uint32_t before = static_cast<uint32_t>(c.qInt("before", 0x7fffffff, 1, 0x7fffffff));
        std::vector<uint32_t> ids;
        auto& ms = store.messagesByConv.of(id);
        for (size_t i = ms.size(); i-- > 0 && ids.size() < 60;) {
            if (ms[i] <= me.clearedUpTo) break;
            if (ms[i] < before) ids.push_back(ms[i]);
        }
        for (size_t i = ids.size(); i-- > 0;) {
            auto& m = *store.messages.get(ids[i]);
            json x = {{"id", ids[i]},   {"from", userJson(m.sender, 0)},   {"mine", m.sender == c.user},
                      {"atMs", m.atMs}, {"text", store.text.read(m.body)}, {"system", m.kind == SystemMsg}};
            if (m.kind == SongCard) x["song"] = canHear(m.ref, c.user) ? songJson(m.ref, c.user) : json(nullptr);
            if (m.kind == PlaylistCard)
                x["playlist"] = canSeePlaylist(m.ref, c.user) ? playlistJson(m.ref, c.user) : json(nullptr);
            json rs = json::array();
            for (uint32_t r : store.reactionsByMsg.of(ids[i])) {
                auto& q = *store.reactions.get(r);
                if (q.active)
                    rs.push_back(
                        {{"emoji", q.emoji}, {"who", store.users.get(q.user)->display}, {"mine", q.user == c.user}});
            }
            x["reactions"] = rs;
            a.push_back(x);
        }
        o["messages"] = a;
        return o;
    });
    on(s, "POST", "/messages/conversations/:id/messages", Access::SignedIn, [=](Ctx& c) {
        uint32_t id = c.id();
        Draft d = draft(c, "text");
        return queue->submit([&] {
            uint32_t row = need(id, c.user, true);
            checkCard(d, c.user);
            if (!store.conversations.get(id)->group)
                for (uint32_t m : store.membersByConv.of(id)) {
                    auto& x = *store.members.get(m);
                    if (x.user == c.user) continue;
                    if (!store.users.get(x.user)->active) throw forbidden("This account no longer exists.");
                    if (blocked(x.user, c.user)) throw forbidden("You can't message this person.");
                    if (x.state != 1)
                        throw ApiError(409, "request_waiting", "They haven't accepted your message request yet.");
                }
            Txn t(store, Event::Message, c.user, id);
            json left = spend(t, c.user, Limit::Messages);
            uint32_t mid = post(t, id, c.user, d.kind, d.ref, d.text);
            Member me = *store.members.get(row);
            me.lastRead = mid;
            t.put(store.members, row, me);
            t.commit();
            return json{{"id", mid}, {"allowance", left}};
        });
    });
    on(s, "POST", "/messages/conversations/:id/read", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            uint32_t row = need(id, c.user, true);
            auto& ms = store.messagesByConv.of(id);
            Member m = *store.members.get(row);
            if (!ms.empty() && m.lastRead < ms.back()) {
                m.lastRead = ms.back();
                Txn t(store, Event::Read, c.user, id);
                t.put(store.members, row, m);
                t.commit();
            }
            return json{{"ok", true}};
        });
    });
    auto answer = [=](Ctx& c, bool yes) {
        uint32_t id = c.id();
        return queue->submit([&] {
            auto* r = store.requests.get(id);
            if (!r || r->to != c.user || r->state != 1) throw notFound("That request");
            Request q = *r;
            q.state = yes ? 2 : 3;
            Txn t(store, Event::MessageRequest, c.user, q.conversation, q.from);
            t.put(store.requests, id, q);
            uint32_t row = memberRow(store, q.conversation, c.user);
            Member m = *store.members.get(row);
            m.state = yes ? 1 : 2;
            t.put(store.members, row, m);
            t.commit();
            return json{{"ok", true}, {"conversationId", q.conversation}};
        });
    };
    on(s, "POST", "/messages/requests/:id/accept", Access::SignedIn, [answer](Ctx& c) { return answer(c, true); });
    on(s, "POST", "/messages/requests/:id/reject", Access::SignedIn, [answer](Ctx& c) { return answer(c, false); });
    on(s, "POST", "/messages/:id/reactions", Access::SignedIn, [this, need](Ctx& c) {
        uint32_t id = c.id();
        std::string e = c.str("emoji", 1, 16, "Reaction");
        bool ok = false;
        for (auto* k : {"❤️", "🔥", "😂", "😢", "👏", "🎧"})
            ok |= e == k;
        if (!ok) throw badInput("Pick one of the available reactions.");
        return queue->submit([&] {
            auto* m = store.messages.get(id);
            if (!m) throw notFound("That message");
            need(m->conversation, c.user, true);
            uint32_t row = 0;
            for (uint32_t r : store.reactionsByMsg.of(id))
                if (store.reactions.get(r)->user == c.user) row = r;
            Txn t(store, Event::Reaction, c.user, id);
            Reaction x;
            x.message = id;
            x.user = c.user;
            x.emoji = e;
            x.active = 1;
            if (row) {
                x.active = !(store.reactions.get(row)->active && store.reactions.get(row)->emoji == e);
                t.put(store.reactions, row, x);
            } else {
                row = t.add(store.reactions, x);
                t.onCommit([this, id, row] { store.reactionsByMsg.add(id, row); });
            }
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "DELETE", "/messages/conversations/:id", Access::SignedIn, [this, need](Ctx& c) {  // clears it for you only
        uint32_t id = c.id();
        return queue->submit([&] {
            uint32_t row = need(id, c.user, true);
            auto& ms = store.messagesByConv.of(id);
            Member m = *store.members.get(row);
            if (!ms.empty()) m.clearedUpTo = m.lastRead = ms.back();
            Txn t(store, Event::ConversationLeave, c.user, id, 0, "cleared");
            t.put(store.members, row, m);
            t.commit();
            return json{{"ok", true}};
        });
    });
    on(s, "POST", "/messages/conversations/:id/members", Access::SignedIn, [=](Ctx& c) {
        uint32_t id = c.id();
        std::string n = lower(c.str("username", 1, 24, "Username"));
        return queue->submit([&] {
            uint32_t row = need(id, c.user, true);
            if (!store.conversations.get(id)->group) throw badInput("Only groups can have more people.");
            if (!store.members.get(row)->admin) throw forbidden("Only the group admin can add people.");
            auto* u = store.userByName.find(n);
            if (!u || blocked(*u, c.user)) throw notFound("Someone called @" + n);
            uint32_t old = memberRow(store, id, *u);
            if (old && store.members.get(old)->state != 2)
                throw ApiError(409, "duplicate", "@" + n + " is already in this group or has been invited.");
            size_t in = 0;
            for (uint32_t m : store.membersByConv.of(id))
                in += store.members.get(m)->state != 2;
            if (in >= 31) throw ApiError(409, "group_full", "Groups can have up to 31 people.");
            Txn t(store, Event::ConversationCreate, c.user, id, *u);
            bool knows = store.linked(FollowUser, *u, c.user);
            addMember(t, id, *u, knows ? 1 : 0, 0);
            if (!knows) ask(t, id, c.user, *u);
            post(t, id, c.user, SystemMsg, 0, "invited " + store.users.get(*u)->display);
            t.commit();
            return json{{"ok", true}, {"pending", !knows}};
        });
    });
    on(s, "DELETE", "/messages/conversations/:id/members/:userId", Access::SignedIn,
       [=](Ctx& c) {  // leave, or be removed by the group admin
           uint32_t id = c.id(), u = c.id("userId");
           return queue->submit([&] {
               uint32_t me = need(id, c.user, true);
               if (!store.conversations.get(id)->group) throw badInput("You can only leave groups.");
               if (u != c.user && !store.members.get(me)->admin)
                   throw forbidden("Only the group admin can remove people.");
               uint32_t row = memberRow(store, id, u);
               if (!row || store.members.get(row)->state == 2) throw notFound("That member");
               Txn t(store, Event::ConversationLeave, c.user, id, u);
               Member m = *store.members.get(row);
               bool admin = m.admin;
               m.state = 2;
               m.admin = 0;
               t.put(store.members, row, m);
               for (uint32_t r : store.requestsTo.of(u)) {
                   Request q = *store.requests.get(r);
                   if (q.conversation == id && q.state == 1) {
                       q.state = 3;
                       t.put(store.requests, r, q);
                   }
               }
               if (admin)
                   for (uint32_t k : store.membersByConv.of(id))
                       if (k != row && store.members.get(k)->state == 1) {
                           Member n = *store.members.get(k);
                           n.admin = 1;
                           t.put(store.members, k, n);
                           break;
                       }
               post(t, id, c.user, SystemMsg, 0,
                    u == c.user ? "left the group" : "removed " + store.users.get(u)->display);
               t.commit();
               return json{{"ok", true}};
           });
       });
}
}  // namespace sw

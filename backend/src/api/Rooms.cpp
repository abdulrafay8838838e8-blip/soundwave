// Listening rooms. What is synchronized is the playback STATE (song, position, playing);
// each browser plays its own audio and corrects itself on every poll, so expect rooms to
// agree to within about a second, not perfectly. Rooms live in memory and end on restart.
#include "api/App.h"

namespace sw {
using RoomPtr = std::shared_ptr<Room>;

static std::vector<Room::Entry> playOrder(const Room& r) {
#ifdef SW_HAS_HEAP
    auto first = [](const Room::Entry& a, const Room::Entry& b) {
        return a.votes.size() > b.votes.size() || (a.votes.size() == b.votes.size() && a.order < b.order);
    };
    Heap<Room::Entry, decltype(first)> h(first);
    for (auto& e : r.queue)
        h.push(e);
    std::vector<Room::Entry> out;
    while (!h.empty())
        out.push_back(h.pop());
    return out;
#else
    return r.queue;  // first come, first played; voting is locked
#endif
}
static bool in(const Room& r, uint32_t u) {
    for (uint32_t m : r.members)
        if (m == u) return true;
    return false;
}

void App::roomRoutes(httplib::Server& s) {
    auto need = [this](Ctx& c, bool member) -> RoomPtr {
        std::string code = c.req.path_params.at("code");
        for (char& x : code)
            if (x >= 'a' && x <= 'z') x = static_cast<char>(x - 32);
        for (auto& r : rooms)
            if (r->code == code) {
                if (member && !in(*r, c.user)) throw forbidden("Join the room first.");
                return r;
            }
        throw ApiError(404, "not_found", "That room has ended or the code is wrong.");
    };
    auto view = [this](const Room& r, uint32_t user) {
        uint64_t now = nowMs(), pos = r.positionMs + (r.playing ? now - r.changedMs : 0);
        json o = {{"code", r.code},
                  {"name", r.name},
                  {"open", r.open},
                  {"host", userJson(r.host, 0)},
                  {"isHost", r.host == user},
                  {"joined", in(r, user)},
                  {"playing", r.playing},
                  {"positionMs", pos},
                  {"nowMs", now},
                  {"revision", r.revision},
                  {"max", store.config[MaxRoomMembers]}};
        o["song"] = r.song && canHear(r.song, user) ? songJson(r.song, user) : json(nullptr);
        o["members"] = json::array();
        o["queue"] = json::array();
        for (uint32_t m : r.members) {
            json u = userJson(m, 0);
            {
                std::lock_guard<std::mutex> l(seenMutex_);
                u["here"] = m < lastSeen_.size() && lastSeen_[m] + 15000 > now;
            }
            o["members"].push_back(u);
        }
        for (auto& e : playOrder(r))
            if (canHear(e.song, user))
                o["queue"].push_back({{"song", songJson(e.song, user)},
                                      {"by", store.users.get(e.by)->display},
                                      {"votes", e.votes.size()},
                                      {"voted", e.votes.count(user) > 0}});
#ifdef SW_HAS_HEAP
        o["voting"] = true;
#else
        o["voting"] = false;
        o["votingNeeds"] = "Heap.h";
#endif
        return o;
    };
    auto advance = [](Room& r) {
        auto q = playOrder(r);
        r.positionMs = 0;
        r.changedMs = nowMs();
        if (q.empty()) {
            r.song = 0;
            r.playing = false;
            return;
        }
        r.song = q[0].song;
        r.playing = true;
        for (size_t i = 0; i < r.queue.size(); ++i)
            if (r.queue[i].song == r.song) {
                r.queue.erase(r.queue.begin() + static_cast<long>(i));
                break;
            }
    };

    on(s, "GET", "/rooms", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (auto& r : rooms)
            if ((r->open || in(*r, c.user)) && !blocked(r->host, c.user))
                a.push_back(
                    {{"code", r->code},
                     {"name", r->name},
                     {"host", userJson(r->host, 0)},
                     {"members", r->members.size()},
                     {"joined", in(*r, c.user)},
                     {"song", r->song && canHear(r->song, c.user) ? songJson(r->song, c.user) : json(nullptr)}});
        return json{{"rooms", a}};
    });
    on(s, "POST", "/rooms", Access::SignedIn, [this, view](Ctx& c) {
        auto r = std::make_shared<Room>();
        r->name = c.str("name", 1, 50, "Room name");
        r->open = c.flag("open", false);
        r->host = c.user;
        r->members = {c.user};
        r->createdMs = r->changedMs = nowMs();
        uint32_t song = c.body.contains("songId") ? c.num("songId") : 0;
        static const char* a = "ABCDEFGHJKLMNPQRSTUVWXYZ23456789";
        for (unsigned char x : randomBytes(8))
            r->code += a[x & 31];
        return queue->submit([&] {
            size_t mine = 0;
            for (auto& x : rooms)
                mine += x->host == c.user;
            if (mine >= 3) throw ApiError(409, "too_many_rooms", "You're already hosting 3 rooms. End one first.");
            if (song) {
                needSong(song, c.user);
                if (store.songs.get(song)->visibility != Public)
                    throw badInput("Private uploads can't be played in a room.");
                r->song = song;
            }
            rooms.push_back(r);
            return view(*r, c.user);
        });
    });
    on(s, "GET", "/rooms/:code", Access::SignedIn, [this, need, view](Ctx& c) {
        ReadLock l(store.mutex);
        return view(*need(c, false), c.user);
    });
    on(s, "POST", "/rooms/:code/join", Access::SignedIn, [this, need, view](Ctx& c) {
        return queue->submit([&] {
            auto r = need(c, false);
            if (blocked(r->host, c.user)) throw notFound("That room");
            if (!in(*r, c.user)) {
                if (r->members.size() >= static_cast<size_t>(store.config[MaxRoomMembers]))
                    throw ApiError(409, "room_full",
                                   "Room is full (" + std::to_string(store.config[MaxRoomMembers]) + " people).");
                r->members.push_back(c.user);
                ++r->revision;
            }
            return view(*r, c.user);
        });
    });
    on(s, "POST", "/rooms/:code/leave", Access::SignedIn, [this, need](Ctx& c) {
        return queue->submit([&] {
            auto r = need(c, true);
            for (size_t i = 0; i < r->members.size(); ++i)
                if (r->members[i] == c.user) {
                    r->members.erase(r->members.begin() + static_cast<long>(i));
                    break;
                }
            ++r->revision;
            if (r->members.empty()) {
                for (size_t i = 0; i < rooms.size(); ++i)
                    if (rooms[i] == r) {
                        rooms.erase(rooms.begin() + static_cast<long>(i));
                        break;
                    }
            } else if (r->host == c.user)
                r->host = r->members[0];
            return json{{"ok", true}};
        });
    });
    on(s, "POST", "/rooms/:code/queue", Access::SignedIn, [this, need, view](Ctx& c) {
        uint32_t song = c.num("songId");
        return queue->submit([&] {
            auto r = need(c, true);
            needSong(song, c.user);
            if (store.songs.get(song)->visibility != Public)
                throw badInput("Private uploads can't be played in a room.");
            if (r->queue.size() >= 100) throw ApiError(409, "queue_full", "The room's queue is full.");
            for (auto& e : r->queue)
                if (e.song == song) throw ApiError(409, "duplicate", "That song is already in the queue.");
            r->queue.push_back({song, c.user, ++r->orders, {}});
            ++r->revision;
            return view(*r, c.user);
        });
    });
    on(s, "POST", "/rooms/:code/vote", Access::SignedIn, [this, need, view]([[maybe_unused]] Ctx& c) -> json {
#ifdef SW_HAS_HEAP
        uint32_t song = c.num("songId");
        return queue->submit([&] {
            auto r = need(c, true);
            for (auto& e : r->queue)
                if (e.song == song) {
                    if (!e.votes.erase(c.user)) e.votes.insert(c.user);
                    ++r->revision;
                    return view(*r, c.user);
                }
            throw notFound("That song in the queue");
        });
#else
        throw NeedsStructure{"heap", "Heap.h"};
#endif
    });
    on(s, "POST", "/rooms/:code/control", Access::SignedIn, [this, need, view, advance](Ctx& c) {
        std::string a = c.str("action", 1, 10, "Action");
        return queue->submit([&] {
            auto r = need(c, true);
            if (r->host != c.user) throw forbidden("Only the host controls playback.");
            uint64_t now = nowMs(), pos = r->positionMs + (r->playing ? now - r->changedMs : 0);
            if (a == "play") {
                if (!r->song)
                    advance(*r);
                else {
                    r->positionMs = pos;
                    r->changedMs = now;
                    r->playing = true;
                }
            } else if (a == "pause") {
                r->positionMs = pos;
                r->changedMs = now;
                r->playing = false;
            } else if (a == "seek") {
                r->positionMs = r->song ? std::min(c.num("positionMs"), store.songs.get(r->song)->durationMs) : 0;
                r->changedMs = now;
            } else if (a == "next") {
                if (c.body.contains("songId") && c.num("songId") != r->song) return view(*r, c.user);
                advance(*r);
            }  // a late "song ended" can't skip twice
            else if (a == "song") {
                needSong(c.num("songId"), c.user);
                if (store.songs.get(c.num("songId"))->visibility != Public)
                    throw badInput("Private uploads can't be played in a room.");
                r->song = c.num("songId");
                r->positionMs = 0;
                r->changedMs = now;
                r->playing = true;
            } else
                throw badInput("Unknown control.");
            ++r->revision;
            return view(*r, c.user);
        });
    });
}
}  // namespace sw

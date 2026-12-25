// What each kind of record looks like to a given viewer, and who may see it.
#include <cmath>
#include "api/App.h"

namespace sw {

bool App::canHear(uint32_t id, uint32_t viewer) const {
    const Song* s = store.songs.get(id);
    return s && s->active && (s->visibility == Public || s->uploader == viewer) &&
           !(s->uploader && viewer && blocked(s->uploader, viewer));
}
const Song& App::needSong(uint32_t id, uint32_t viewer) const {
    if (!canHear(id, viewer)) throw notFound("That song");
    return *store.songs.get(id);
}
const User& App::needUser(uint32_t id, uint32_t viewer) const {
    const User* u = store.users.get(id);
    if (!u || !u->active || blocked(id, viewer)) throw notFound("That person");
    return *u;
}
bool App::canSeeProfile(uint32_t t, uint32_t v) const {
    const User* u = store.users.get(t);
    if (!u || !u->active || blocked(t, v)) return false;
    return t == v || u->profile == Public || store.linked(FollowUser, t, v);
}
bool App::canSeeActivity(uint32_t t, uint32_t v) const {
    if (t == v) return true;
    if (!canSeeProfile(t, v)) return false;
    uint8_t a = store.users.get(t)->activity;
    return a == Public || (a == Followers && store.linked(FollowUser, v, t));
}
bool App::canEditPlaylist(uint32_t p, uint32_t u) const {
    const Playlist* x = store.playlists.get(p);
    return x && x->active && (x->owner == u || (x->collaborative && store.linked(PlaylistEditor, u, p)));
}
bool App::canSeePlaylist(uint32_t p, uint32_t u) const {
    const Playlist* x = store.playlists.get(p);
    return x && x->active && (canEditPlaylist(p, u) || (x->isPublic && !blocked(x->owner, u)));
}

json App::artistJson(uint32_t id) const {
    const Artist& a = *store.artists.get(id);
    return {{"id", id},
            {"name", a.name},
            {"origin", a.origin},
            {"genre", a.genre ? store.genres.get(a.genre)->name : ""},
            {"bio", store.text.read(a.bio)}};
}
json App::albumJson(uint32_t id) const {
    const Album& a = *store.albums.get(id);
    size_t n = 0;
    for (uint32_t s : store.songsByAlbum.of(id))
        n += store.songs.get(s)->active;
    auto& tracks = store.songsByAlbum.of(id);
    return {{"id", id},
            {"title", a.title},
            {"year", a.year},
            {"artist", {{"id", a.artist}, {"name", store.artists.get(a.artist)->name}}},
            {"songCount", n},
            {"addedMs", a.addedMs},
            {"art", tracks.empty() ? json::array() : songJson(tracks[0], 0)["vector"]}};
}
json App::songJson(uint32_t id, uint32_t viewer) const {
    const Song& s = *store.songs.get(id);
    const Artist& a = *store.artists.get(s.artist);
    json v = json::array();
    if (id < store.vectorOfSong.size() && store.vectorOfSong[id])
        if (auto* it = store.vectors.find(store.vectorOfSong[id]))
            for (float f : it->v)
                v.push_back(std::round(f * 100) / 100);
    json o = {{"id", id},
              {"title", s.title},
              {"artist", {{"id", s.artist}, {"name", a.name}}},
              {"album", {{"id", s.album}, {"title", store.albums.get(s.album)->title}}},
              {"genre", {{"id", s.genre}, {"name", store.genres.get(s.genre)->name}}},
              {"language", s.language},
              {"moods", s.moods},
              {"durationMs", s.durationMs},
              {"year", s.year},
              {"bpm", s.bpm},
              {"plays", store.playCount[id]},
              {"provenance", s.provenance == Curated ? "curated" : "predicted"},
              {"addedMs", s.addedMs},
              {"vector", v},
              {"private", s.visibility != Public}};
    if (viewer) {
        o["liked"] = store.linked(LikeSong, viewer, id);
        o["mine"] = s.uploader == viewer;
    }
    return o;
}
json App::songList(const std::vector<uint32_t>& ids, uint32_t viewer) const {
    json a = json::array();
    for (uint32_t i : ids)
        if (canHear(i, viewer)) a.push_back(songJson(i, viewer));
    return a;
}

json App::userJson(uint32_t id, uint32_t viewer) const {
    const User& u = *store.users.get(id);
    json o = {{"id", id},
              {"username", u.username},
              {"display", u.display},
              {"avatar", u.avatarVersion},
              {"private", u.profile != Public},
              {"simulated", u.simulated == 1}};
    if (viewer) {
        o["following"] = store.linked(FollowUser, viewer, id);
        o["followsYou"] = store.linked(FollowUser, id, viewer);
        o["you"] = id == viewer;
    }
    return o;
}

std::vector<uint32_t> App::playlistSongs(uint32_t p, std::vector<uint32_t>* itemIds) const {
    std::vector<uint32_t> rows;
    for (uint32_t i : store.itemsByPlaylist.of(p))
        if (store.items.get(i)->active) rows.push_back(i);
    sortArray(rows, [this](uint32_t a, uint32_t b) {
        auto &x = *store.items.get(a), &y = *store.items.get(b);
        return x.position < y.position || (x.position == y.position && a < b);
    });
    std::vector<uint32_t> songs;
    for (uint32_t r : rows)
        songs.push_back(store.items.get(r)->song);
    if (itemIds) *itemIds = rows;
    return songs;
}
json App::playlistJson(uint32_t id, uint32_t viewer) const {
    const Playlist& p = *store.playlists.get(id);
    auto songs = playlistSongs(id);
    json art = json::array();
    uint64_t ms = 0;
    for (uint32_t s : songs)
        if (canHear(s, viewer)) {
            ms += store.songs.get(s)->durationMs;
            if (art.size() < 4) art.push_back(songJson(s, 0)["vector"]);
        }
    return {{"id", id},
            {"name", p.name},
            {"description", p.description},
            {"owner", userJson(p.owner, 0)},
            {"collaborative", p.collaborative == 1},
            {"public", p.isPublic == 1},
            {"updatedMs", p.updatedMs},
            {"songCount", songs.size()},
            {"durationMs", ms},
            {"art", art},
            {"canEdit", viewer && canEditPlaylist(id, viewer)},
            {"isOwner", p.owner == viewer}};
}

// ---------------------------------------------------------------- ranking
std::vector<uint32_t> App::trending(
    size_t n, uint32_t viewer) const {  // recent plays count more: a play loses half its weight every 3 days
    std::vector<float> w(store.songs.count() + 1, 0);
    uint64_t now = nowMs();
    size_t seen = 0;
    for (size_t i = store.plays.count(); i >= 1 && seen < 20000; --i, ++seen) {
        const Play& p = *store.plays.get(static_cast<uint32_t>(i));
        double days = double(now - std::min(now, p.atMs)) / 86400000.0;
        if (p.song < w.size()) w[p.song] += static_cast<float>(std::pow(0.5, days / 3));
    }
    std::vector<uint32_t> ids;
    for (uint32_t i = 1; i < w.size(); ++i)
        if (w[i] > 0 && canHear(i, viewer)) ids.push_back(i);
    sortArray(ids, [&](uint32_t a, uint32_t b) { return w[a] > w[b] || (w[a] == w[b] && a < b); });
    if (ids.size() > n) ids.resize(n);
    return ids;
}

bool App::tasteOf(uint32_t user, Vec& out) const {  // weighted average of what this person likes and plays
    Vec sum{};
    float total = 0;
    auto add = [&](uint32_t song, float w) {
        if (song >= store.vectorOfSong.size() || !store.vectorOfSong[song]) return;
        auto* it = store.vectors.find(store.vectorOfSong[song]);
        if (!it) return;
        Vec c = centred(it->v);
        for (size_t i = 0; i < DIM; ++i)
            sum[i] += w * c[i];
        total += std::fabs(w);
    };
    for (uint32_t s : store.linkedFrom(LikeSong, user))
        add(s, 3);
    for (uint32_t s : store.linkedFrom(MoreLike, user))
        add(s, 2);
    auto& pl = store.playsByUser.of(user);
    size_t from = pl.size() > 200 ? pl.size() - 200 : 0;
    for (size_t i = from; i < pl.size(); ++i)
        add(store.plays.get(pl[i])->song, 1);
    if (total < 2) return false;
    for (uint32_t s : store.linkedFrom(LessLike, user))
        add(s, -2);
    for (size_t i = 0; i < DIM; ++i)
        out[i] = std::min(1.0f, std::max(0.0f, 0.5f + 0.5f * sum[i] / total));
    return true;
}

// Stage 2 of search. Cosine picks the candidates, but one word can move several attributes ("calm"
// also means slow and gentle), so it can outvote a second word. "Asked for" looks only at the
// attributes the query clearly wants (above 0.85) and averages how strongly the song has each one.
// Final score = 0.375 cosine + 0.375 asked-for + 0.10 language + 0.10 your taste + up to 0.15 your feedback,
// then a small penalty for repeating an artist so one name can't fill the list.
std::vector<App::Ranked> App::rank(const std::vector<Hit>& hits, uint32_t viewer, size_t n, bool diversify,
                                   const Vec* query) const {
    Vec taste;
    bool known = viewer && tasteOf(viewer, taste);
    std::string lang = viewer ? store.users.get(viewer)->language : "";
    std::vector<Ranked> pool;
    for (auto& h : hits) {
        const Song& s = *store.songs.get(h.song);
        float match = h.score;
        if (query) {
            Vec song = centred(store.vectors.find(h.vector)->v);
            float sum = 0;
            int wanted = 0;
            for (size_t i = 0; i < DIM; ++i)
                if ((*query)[i] > 0.85f) {
                    sum += song[i];
                    ++wanted;
                }
            if (wanted) match = 0.5f * h.score + 0.5f * sum / static_cast<float>(wanted);
        }
        Ranked r{h.song, 0.75f * match, match, {}};
        if (match > 0.6f)
            r.why.push_back("strong match");
        else if (match > 0.3f)
            r.why.push_back("good match");
        if (!lang.empty() && s.language == lang) {
            r.score += 0.10f;
            r.why.push_back("in " + lang);
        }
        if (known) {
            float t = cosine(taste, store.vectors.find(h.vector)->v);
            r.score += 0.10f * t;
            if (t > 0.5f) r.why.push_back("close to what you play");
        }
        if (viewer && store.linked(MoreLike, viewer, h.song)) {
            r.score += 0.15f;
            r.why.push_back("you asked for more like this");
        }
        if (viewer && store.linked(LessLike, viewer, h.song)) {
            r.score -= 0.15f;
            r.why.push_back("you asked for less like this");
        }
        pool.push_back(std::move(r));
    }
    auto better = [](const Ranked& a, const Ranked& b) {
        return a.score > b.score || (a.score == b.score && a.song < b.song);
    };
    if (diversify) {
        sortArray(pool, better);
        std::vector<uint32_t> artists;
        for (auto& r : pool) {
            uint32_t a = store.songs.get(r.song)->artist;
            int rep = 0;
            for (uint32_t x : artists)
                rep += x == a;
            r.score -= 0.05f * static_cast<float>(rep);
            artists.push_back(a);
        }
    }
    sortArray(pool, better);
    if (pool.size() > n) pool.resize(n);
    return pool;
}

static bool artistVector(const Store& s, uint32_t artist, Vec& out) {
    Vec sum{};
    int n = 0;
    for (uint32_t id : s.songsByArtist.of(artist))
        if (s.songs.get(id)->active && s.songs.get(id)->visibility == Public && s.vectorOfSong[id])
            if (auto* it = s.vectors.find(s.vectorOfSong[id])) {
                for (size_t i = 0; i < DIM; ++i)
                    sum[i] += it->v[i];
                ++n;
            }
    if (!n) return false;
    for (size_t i = 0; i < DIM; ++i)
        out[i] = sum[i] / static_cast<float>(n);
    return true;
}
std::vector<uint32_t> App::relatedArtists(uint32_t artist, size_t n) const {
    Vec me;
    std::vector<std::pair<float, uint32_t>> all;
    std::vector<uint32_t> out;
    if (!artistVector(store, artist, me)) return out;
    for (uint32_t i = 1; i <= store.artists.count(); ++i) {
        Vec v;
        if (i != artist && store.artists.get(i)->active && artistVector(store, i, v)) all.push_back({cosine(me, v), i});
    }
    sortArray(all, [](auto& a, auto& b) { return a.first > b.first || (a.first == b.first && a.second < b.second); });
    for (auto& p : all)
        if (out.size() < n) out.push_back(p.second);
    return out;
}

}  // namespace sw

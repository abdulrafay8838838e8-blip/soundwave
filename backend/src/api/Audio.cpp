#include <openssl/crypto.h>
#include <openssl/evp.h>
#include <openssl/hmac.h>
#include "api/App.h"

namespace sw {

// Walks the real structure of the file. The name and the browser's MIME type are never trusted.
AudioInfo inspectAudio(const std::string& b) {
    auto u8 = [&](size_t i) {
        return static_cast<uint32_t>(static_cast<unsigned char>(b[i]));
    };
    auto le = [&](size_t i, int n) {
        uint32_t v = 0;
        for (int k = 0; k < n; ++k)
            v |= u8(i + static_cast<size_t>(k)) << (8 * k);
        return v;
    };
    auto finish = [](uint8_t f, double ms, const char* m) {
        if (ms < 5000) throw badInput("That track is shorter than 5 seconds.");
        if (ms > 15 * 60000) throw badInput("Tracks can be up to 15 minutes long.");
        return AudioInfo{f, static_cast<uint32_t>(ms), m};
    };
    if (b.size() > 44 && b.compare(0, 4, "RIFF") == 0 && b.compare(8, 4, "WAVE") == 0) {
        size_t at = 12;
        uint32_t rate = 0, data = 0;
        bool pcm = false;
        while (at + 8 <= b.size()) {
            uint32_t n = le(at + 4, 4);
            if (b.compare(at, 4, "fmt ") == 0 && at + 24 <= b.size()) {
                uint32_t f = le(at + 8, 2);
                pcm = f == 1 || f == 3 || f == 0xFFFE;
                rate = le(at + 16, 4);
            }
            if (b.compare(at, 4, "data") == 0) {
                if (at + 8 + uint64_t(n) > b.size())
                    throw badInput("That WAV file is cut short. Try exporting it again.");
                data = n;
            }
            uint64_t next = uint64_t(at) + 8 + n + (n & 1);
            if (next > b.size()) break;
            at = static_cast<size_t>(next);
        }
        if (!pcm || !rate || !data)
            throw badInput("That WAV file can't be played in a browser. Export it as PCM WAV or MP3.");
        return finish(1, 1000.0 * data / rate, "audio/wav");
    }
    size_t at = 0;
    if (b.size() > 10 && b.compare(0, 3, "ID3") == 0)
        at = 10 + ((u8(6) & 127) << 21 | (u8(7) & 127) << 14 | (u8(8) & 127) << 7 | (u8(9) & 127));
    static const int br1[] = {0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320, 0},
                     br2[] = {0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160, 0},
                     sr[] = {44100, 48000, 32000, 0};
    double ms = 0;
    size_t frames = 0, used = 0, start = at;
    while (at + 4 <= b.size()) {  // every MPEG frame must lead exactly to the next
        uint32_t ver = (u8(at + 1) >> 3) & 3, layer = (u8(at + 1) >> 1) & 3, bi = u8(at + 2) >> 4,
                 si = (u8(at + 2) >> 2) & 3;
        if (u8(at) != 0xFF || (u8(at + 1) & 0xE0) != 0xE0 || ver == 1 || layer != 1 || bi == 0 || bi == 15 || si == 3) {
            if (frames) break;
            if (at - start > 4096) break;
            ++at;
            continue;
        }
        int rate = sr[si] >> (ver == 3   ? 0
                              : ver == 2 ? 1
                                         : 2),
            kbps = ver == 3 ? br1[bi] : br2[bi], samples = ver == 3 ? 1152 : 576;
        size_t len = static_cast<size_t>(samples / 8 * kbps * 1000 / rate) + ((u8(at + 2) >> 1) & 1);
        ms += 1000.0 * samples / rate;
        ++frames;
        used += len;
        at += len;
    }
    if (frames < 50 || used * 10 < (b.size() - std::min(start, b.size())) * 8)
        throw badInput("That isn't a playable MP3 or WAV file. Other formats aren't supported yet.");
    return finish(2, ms, "audio/mpeg");
}

static fs::path assetPath(const Store& s, const Song& x) {
    return s.dir / "assets" /
           (hex(std::string(x.audioHash.begin(), x.audioHash.end())) + (x.format == 1 ? ".wav" : ".mp3"));
}

void App::audioRoutes(httplib::Server& s) {
    on(s, "GET", "/songs/:id/stream", Access::SignedIn, [this](Ctx& c) {
        ReadLock l(store.mutex);
        needSong(c.id(), c.user);
        return json{{"url", "/audio/" + std::to_string(c.id()) + "?t=" + ticket(c.id(), c.user)}};
    });
    on(s, "GET", "/audio/:id", Access::Anyone, [this](Ctx& c) -> json {
        std::string t = c.q("t");
        uint32_t song = c.id();
        size_t dot = t.rfind('.');
        unsigned songIn = 0, user = 0;
        unsigned long long until = 0;
        ApiError denied(403, "link_expired", "This audio link has expired. Press play again.");
        if (dot == std::string::npos || std::sscanf(t.c_str(), "%u.%u.%llu", &songIn, &user, &until) != 3 ||
            songIn != song || until * 1000 < nowMs())
            throw denied;
        std::string body = t.substr(0, dot), given = t.substr(dot + 1);
        unsigned char mac[32];
        unsigned n = 0;
        HMAC(EVP_sha256(), secret_.data(), static_cast<int>(secret_.size()),
             reinterpret_cast<const unsigned char*>(body.data()), body.size(), mac, &n);
        std::string want = hex(std::string(reinterpret_cast<char*>(mac), 32));
        if (given.size() != want.size() || CRYPTO_memcmp(given.data(), want.data(), want.size()) != 0) throw denied;
        fs::path p;
        const char* mime;
        {
            ReadLock l(store.mutex);
            const Song& x = needSong(song, user);
            p = assetPath(store, x);
            mime = x.format == 1 ? "audio/wav" : "audio/mpeg";
        }
        auto f = std::make_shared<std::ifstream>(p, std::ios::binary);
        std::error_code e;
        auto size = fs::file_size(p, e);
        if (!*f || e) {
            store.log("audio file missing for song " + std::to_string(song));
            throw ApiError(404, "audio_missing", "The audio file for this song is missing on the server.");
        }
        c.res.set_header("Cache-Control", "private, max-age=3600");
        c.res.set_content_provider(
            size, mime,
            [f](size_t off, size_t len, httplib::DataSink& sink) {  // httplib answers Range requests from this
                char buf[65536];
                f->clear();
                f->seekg(static_cast<long>(off));
                f->read(buf, static_cast<long>(std::min(len, sizeof buf)));
                if (f->gcount() <= 0) return false;
                return sink.write(buf, static_cast<size_t>(f->gcount()));
            });
        return nullptr;
    });

    on(s, "POST", "/songs/upload", Access::SignedIn, [this](Ctx& c) {
        if (!c.req.has_file("audio")) throw badInput("Choose an audio file first.");
        for (auto* k : {"title", "artist", "genre", "moods", "description", "language", "rights", "private"})
            if (c.req.has_file(k)) c.body[k] = c.req.get_file_value(k).content;
        const std::string& audio = c.req.get_file_value("audio").content;
        size_t maxMb = static_cast<size_t>(store.config[MaxUploadMb]);
        if (audio.size() > maxMb * 1024 * 1024)
            throw ApiError(413, "too_large", "That file is over the " + std::to_string(maxMb) + " MB limit.");
        if (c.body.value("rights", "") != "true")
            throw badInput("Please confirm that you own this recording or have permission to share it.");
        Song x;
        x.title = c.str("title", 1, 80, "Title");
        std::string artist = c.str("artist", 1, 60, "Artist"), desc = c.str("description", 0, 300, "Description");
        x.moods = c.str("moods", 0, 60, "Moods");
        x.language = c.str("language", 0, 16, "Language");
        x.visibility = c.body.value("private", "") == "true" ? Private : Public;
        std::string genre = c.str("genre", 1, 32, "Genre");
        AudioInfo info = inspectAudio(audio);
        x.format = info.format;
        x.durationMs = info.durationMs;
        x.bytes = audio.size();
        x.uploader = c.user;
        x.active = 1;
        x.provenance = Predicted;
        std::string h = sha256(audio);
        std::copy(h.begin(), h.end(), x.audioHash.begin());
        // Audio is not analysed. The vector comes from the uploader's own words, and the song page says so.
        Embedding::Result v;
        try {
            v = model.embed(genre + " " + x.moods + " " + desc);
        } catch (const ApiError& e) {
            if (e.code != "not_understood") throw;
            throw badInput(
                "Add a mood or a short description so people can find this song, for example \"calm, acoustic, "
                "night\".");
        }
        fs::path file = assetPath(store, x);
        {
            ReadLock l(store.mutex);
            if (allowance(c.user, Limit::Uploads)["remaining"] == 0)
                throw ApiError(429, "limit_reached", allowance(c.user, Limit::Uploads)["message"],
                               allowance(c.user, Limit::Uploads)["resetsInSec"].get<int>());
        }
        return queue->submit([&] {
            if (auto* d = store.songByAudio.find(h))
                if (store.songs.get(*d)->active)
                    throw ApiError(409, "duplicate",
                                   canHear(*d, c.user)
                                       ? "This recording is already here as \"" + store.songs.get(*d)->title + "\"."
                                       : "This recording is already on SOUNDWAVE.");
            uint32_t g = 0;
            for (uint32_t i = 1; i <= store.genres.count(); ++i)
                if (store.genres.get(i)->active && store.genres.get(i)->name == genre) g = i;
            if (!g) throw badInput("Pick a genre from the list.");
            atomicWrite(file,
                        Blob(audio.begin(),
                             audio.end()));  // asset first: a crash leaves a stray file, never a song without audio
            try {
                Txn t(store, Event::SongAdd, c.user, 0, 0, x.title);
                json left = spend(t, c.user, Limit::Uploads);
                uint32_t a = 0;
                for (uint32_t i = 1; i <= store.artists.count(); ++i)
                    if (store.artists.get(i)->active && store.artists.get(i)->owner == c.user &&
                        store.artists.get(i)->name == artist)
                        a = i;
                if (!a) {
                    Artist n;
                    n.name = artist;
                    n.genre = g;
                    n.owner = c.user;
                    n.active = 1;
                    a = t.add(store.artists, n);
                    t.onCommit([this, a] { store.indexArtist(a); });
                }
                uint32_t al = 0;
                for (uint32_t i : store.albumsByArtist.of(a))
                    if (store.albums.get(i)->title == "Uploads") al = i;
                if (!al) {
                    Album n;
                    n.title = "Uploads";
                    n.artist = a;
                    n.addedMs = nowMs();
                    n.active = 1;
                    al = t.add(store.albums, n);
                    t.onCommit([this, a, al] { store.albumsByArtist.add(a, al); });
                }
                x.artist = a;
                x.album = al;
                x.genre = g;
                x.addedMs = nowMs();
                x.description = t.text(desc);
                uint32_t id = t.add(store.songs, x);
                t.subject(id);
                t.addVector(id, v.v, model.info().id);
                t.onCommit([this, id] {
                    store.indexSong(id);
                    search.rebuild();
                });
                t.commit();
                json o = {{"song", songJson(id, c.user)}, {"allowance", left}, {"unknownWords", v.unknown}};
                return o;
            } catch (...) {
                std::error_code e;
                fs::remove(file, e);
                throw;
            }
        });
    });
    on(s, "DELETE", "/songs/:id", Access::SignedIn, [this](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            Song x = needSong(id, c.user);
            if (x.uploader != c.user && !c.admin) throw forbidden("You can only delete songs you uploaded.");
            if (!x.uploader) throw forbidden("Songs from the built-in catalogue can't be deleted here.");
            Txn t(store, Event::SongAdd, c.user, id, 0, "deleted");
            x.active = 0;
            t.put(store.songs, id, x);
            t.removeVector(store.vectorOfSong[id]);
            t.onCommit([&] {
                store.songByAudio.erase(std::string(x.audioHash.begin(), x.audioHash.end()));
                search.rebuild();
            });
            t.commit();
            std::error_code e;
            fs::remove(assetPath(store, x), e);
            return json{{"ok", true}};
        });
    });
}

}  // namespace sw

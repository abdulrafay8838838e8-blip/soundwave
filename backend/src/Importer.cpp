// Room 2, the music bulk loader. Validates the whole catalogue first, then inserts in
// batches; each batch is one atomic transaction, so a failure or a cancel can never leave
// half a batch behind. Running it again is the retry: songs already present are skipped.
#include <sstream>
#include "api/App.h"

namespace sw {
static std::vector<std::string> csvRow(const std::string& line) {
    std::vector<std::string> out(1);
    bool q = false;
    for (size_t i = 0; i < line.size(); ++i) {
        char ch = line[i];
        if (q) {
            if (ch == '"') {
                if (i + 1 < line.size() && line[i + 1] == '"') {
                    out.back() += '"';
                    ++i;
                } else
                    q = false;
            } else
                out.back() += ch;
        } else if (ch == '"')
            q = true;
        else if (ch == ',')
            out.emplace_back();
        else if (ch != '\r')
            out.back() += ch;
    }
    return out;
}

void Importer::run(Store& s, SearchEngine& engine, const Embedding&, const fs::path& dir, const Submit& submit) {
    auto edit = [&](auto f) {
        std::lock_guard<std::mutex> l(m_);
        f(r_);
    };
    try {
        std::ifstream g(dir / "genres.csv"), in(dir / "catalogue.csv");
        std::string line;
        if (!g || !in) throw std::runtime_error("genres.csv or catalogue.csv is missing from the seed folder");
        std::vector<std::pair<std::string, std::string>> genres;
        std::getline(g, line);
        while (std::getline(g, line)) {
            auto c = csvRow(line);
            if (c.size() == 2) genres.push_back({c[0], c[1]});
        }
        submit([&] {
            Txn t(s, Event::Import, 0, 0, 0, "genres");
            bool any = false;
            for (auto& [name, parent] : genres) {
                uint32_t p = 0, me = 0;
                for (uint32_t i = 1; i <= s.genres.count(); ++i) {
                    if (s.genres.get(i)->name == parent) p = i;
                    if (s.genres.get(i)->name == name) me = i;
                }
                if (me) continue;
                Genre x;
                x.name = name;
                x.parent = p;
                x.active = 1;
                t.add(s.genres, x);
                any = true;
            }
            if (any) t.commit();
        });

        struct Row {
            Song song;
            Vec v;
            std::string artist, album, genre, desc;
            fs::path file;
        };
        std::vector<Row> rows;
        std::getline(in, line);
        auto head = csvRow(line);
        std::vector<std::string> lines;
        while (std::getline(in, line))
            if (!line.empty()) lines.push_back(line);
        edit([&](Report& r) { r.total = lines.size(); });
        for (auto& l : lines) {
            if (cancel_) break;
            auto c = csvRow(l);
            std::string name = c.size() > 1 ? c[1] : "(unnamed row)";
            try {
                if (c.size() != head.size()) throw std::runtime_error("wrong number of columns");
                Row r;
                r.artist = c[2];
                r.album = c[3];
                r.genre = c[4];
                r.desc = c[9];
                r.song.title = c[1];
                r.song.language = c[5];
                r.song.moods = c[8];
                if (r.song.title.empty() || r.artist.empty()) throw std::runtime_error("title and artist are required");
                r.song.year = static_cast<uint16_t>(std::stoi(c[6]));
                r.song.bpm = static_cast<uint16_t>(std::stoi(c[7]));
                for (size_t i = 0; i < DIM; ++i) {
                    if (head[10 + i] != ATTRIBUTES[i])
                        throw std::runtime_error("attribute columns are in the wrong order");
                    r.v[i] = std::stof(c[10 + i]);
                    if (!(r.v[i] >= 0 && r.v[i] <= 1))
                        throw std::runtime_error(std::string(ATTRIBUTES[i]) + " must be between 0 and 1");
                }
                r.file = dir / "audio" / fs::path(c[0]).filename();
                Blob b = readAll(r.file);
                std::string audio(b.begin(), b.end());
                AudioInfo a = inspectAudio(audio);
                std::string h = sha256(audio);
                r.song.format = a.format;
                r.song.durationMs = a.durationMs;
                r.song.bytes = b.size();
                std::copy(h.begin(), h.end(), r.song.audioHash.begin());
                r.song.provenance = Curated;
                r.song.active = 1;
                bool dup = false;
                {
                    ReadLock lk(s.mutex);
                    dup = s.songByAudio.find(h) != nullptr;
                }
                for (auto& o : rows)
                    dup |= o.song.audioHash == r.song.audioHash;
                if (dup) {
                    edit([&](Report& x) {
                        x.duplicates.push_back(name);
                        ++x.done;
                    });
                    continue;
                }
                fs::path to = s.dir / "assets" / (hex(h) + (a.format == 1 ? ".wav" : ".mp3"));
                if (!fs::exists(to)) atomicWrite(to, b);
                rows.push_back(std::move(r));
            } catch (const std::exception& e) {
                edit([&](Report& x) {
                    x.failed.push_back(name + ": " + e.what());
                    ++x.done;
                });
            }
        }
        for (size_t i = 0; i < rows.size() && !cancel_; i += 25) {
            size_t end = std::min(rows.size(), i + 25);
            submit([&] {
                Txn t(s, Event::Import, 0, 0, 0, "songs");
                HashTable<std::string, uint32_t> artists, albums, genreId;
                for (uint32_t k = 1; k <= s.artists.count(); ++k)
                    if (s.artists.get(k)->active && !s.artists.get(k)->owner) artists.insert(s.artists.get(k)->name, k);
                for (uint32_t k = 1; k <= s.albums.count(); ++k)
                    albums.insert(std::to_string(s.albums.get(k)->artist) + "/" + s.albums.get(k)->title, k);
                for (uint32_t k = 1; k <= s.genres.count(); ++k)
                    genreId.insert(s.genres.get(k)->name, k);
                for (size_t k = i; k < end; ++k) {
                    Row& r = rows[k];
                    auto* gid = genreId.find(r.genre);
                    if (!gid) throw std::runtime_error("unknown genre " + r.genre);
                    if (!artists.find(r.artist)) {
                        Artist a;
                        a.name = r.artist;
                        a.origin = "Demo artist";
                        a.genre = *gid;
                        a.active = 1;
                        uint32_t id = t.add(s.artists, a);
                        artists.insert(r.artist, id);
                        t.onCommit([&s, id] { s.indexArtist(id); });
                    }
                    r.song.artist = *artists.find(r.artist);
                    std::string ak = std::to_string(r.song.artist) + "/" + r.album;
                    if (!albums.find(ak)) {
                        Album a;
                        a.title = r.album;
                        a.artist = r.song.artist;
                        a.year = r.song.year;
                        a.addedMs = nowMs();
                        a.active = 1;
                        uint32_t id = t.add(s.albums, a);
                        albums.insert(ak, id);
                        t.onCommit([&s, id, ar = r.song.artist] { s.albumsByArtist.add(ar, id); });
                    }
                    r.song.album = *albums.find(ak);
                    r.song.genre = *gid;
                    r.song.addedMs = nowMs();
                    r.song.description = t.text(r.desc);
                    uint32_t id = t.add(s.songs, r.song);
                    t.addVector(id, r.v, 0);
                    t.onCommit([&s, id] { s.indexSong(id); });
                }
                t.commit();
                engine.rebuild();
            });
            edit([&](Report& r) {
                r.added += end - i;
                r.done += end - i;
            });
        }
        submit([&] {
#ifdef SW_HAS_GENRETREE
            s.genreTree = std::make_unique<GenreTree>();
            for (uint32_t i = 1; i <= s.genres.count(); ++i)
                s.genreTree->add(s.genres.get(i)->parent, i, s.genres.get(i)->name);
#endif
        });
        edit([&](Report& r) { r.state = cancel_ ? "cancelled" : "finished"; });
    } catch (const std::exception& e) {
        edit([&](Report& r) {
            r.state = "failed";
            r.error = e.what();
        });
    }
}
}  // namespace sw

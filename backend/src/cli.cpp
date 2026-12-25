// soundwave_cli: diagnostics for the database files. Stop the server first for verify/rebuild/search.
#include <iomanip>
#include <iostream>
#include "api/App.h"
using namespace sw;

static int usage() {
    std::cout
        << "soundwave_cli <command>\n"
           "  structures              which of the 15 student structures are in this build\n  files                   "
           "header of every .bin file\n  verify                  check every record, the event log and the vector "
           "index\n"
           "  find-user <name>        look a user up through user_index.bin with seeks only\n  log [n]                 "
           "the last n events (default 20)\n  search \"<words>\" [mode]  run the full mood search from the terminal\n"
           "  benchmark               exact search against each index\n  rebuild                 recreate every table "
           "from the event log (old files are kept)\nThe data folder comes from SOUNDWAVE_DATA_DIR (default: data).\n";
    return 2;
}
static const char* EVENTS[] = {"none",
                               "register",
                               "login",
                               "logout",
                               "profile edit",
                               "account deleted",
                               "password change",
                               "song",
                               "play",
                               "like",
                               "unlike",
                               "album save",
                               "follow",
                               "unfollow",
                               "artist follow",
                               "block",
                               "unblock",
                               "report",
                               "playlist create",
                               "playlist edit",
                               "playlist delete",
                               "playlist add",
                               "playlist remove",
                               "playlist reorder",
                               "playlist invite",
                               "playlist undo",
                               "conversation create",
                               "message",
                               "message request",
                               "reaction",
                               "conversation leave",
                               "read",
                               "config change",
                               "plan",
                               "feedback",
                               "usage",
                               "import",
                               "snapshot",
                               "search log"};

int main(int argc, char** argv) {
    if (argc < 2) return usage();
    std::string cmd = argv[1];
    Settings st = Settings::fromEnv();
    fs::path dir = st.dataDir;
    try {
        if (cmd == "structures") {
            for (auto& d : dsaTable())
                std::cout << std::setw(3) << (d.number ? std::to_string(d.number) : "+") << "  " << std::left
                          << std::setw(22) << d.name << std::setw(18) << d.file
                          << (d.state() == DsaState::Student      ? "written by the team"
                              : d.state() == DsaState::TestDouble ? "TEST DOUBLE"
                              : d.state() == DsaState::StandIn    ? "MISSING (slow stand-in)"
                                                                  : "MISSING (feature locked)")
                          << std::right << "\n";
            return 0;
        }
        if (cmd == "files") {
            for (auto& e : fs::directory_iterator(dir))
                if (e.path().extension() == ".bin") {
                    std::ifstream f(e.path(), std::ios::binary);
                    Blob h(64, 0);
                    f.read(reinterpret_cast<char*>(h.data()), 64);
                    try {
                        FileHeader x = FileHeader::decode(h, ByteReader(h.data() + 8, 4).text(4));
                        std::cout << std::left << std::setw(28) << e.path().filename().string() << " " << x.kind << " v"
                                  << x.version << "  records " << std::setw(8) << x.count << " record size "
                                  << std::setw(5) << x.recordSize << " bytes " << fs::file_size(e.path()) << "\n";
                    } catch (const std::exception& er) {
                        std::cout << e.path().filename().string() << "  BAD HEADER: " << er.what() << "\n";
                    }
                }
            return 0;
        }
        if (cmd == "find-user" && argc > 2) {
            uint32_t row = 0;
            int reads = 0;
            if (!lookupIndex(dir / "user_index.bin", "UIDX", fnv64(lower(argv[2])), row, &reads)) {
                std::cout << "not in the index (" << reads << " reads). New users appear after the next checkpoint.\n";
                return 1;
            }
            uint64_t off = FileHeader::SIZE + (uint64_t(row) - 1) * (User::SIZE + 4);
            std::ifstream f(dir / "users.bin", std::ios::binary);
            f.seekg(static_cast<long>(off));
            Blob b(User::SIZE);
            f.read(reinterpret_cast<char*>(b.data()), User::SIZE);
            ByteReader r(b);
            User u = User::decode(r);
            std::cout << "user " << row << " is @" << u.username << " (" << u.display << ")\nindex reads: " << reads
                      << ", then one seek to byte " << off << " = 64 + " << row - 1 << " * " << User::SIZE + 4 << "\n";
            return 0;
        }
        if (cmd == "rebuild") {
            // The log holds every record image ever written, so the tables are disposable.
            if (!fs::exists(dir / Journal::FILE)) {
                std::cerr << "there is no event log in " << dir << "\n";
                return 1;
            }
            fs::path keep = dir / ("before_rebuild_" + std::to_string(nowMs()));
            fs::create_directories(keep);
            Store names;
            for (ITable* t : names.tables())
                if (fs::exists(dir / t->name())) fs::rename(dir / t->name(), keep / t->name());
            for (auto* n : {"text_heap.bin", "compressed_archive.bin", "database_metadata.bin"})
                if (fs::exists(dir / n)) fs::rename(dir / n, keep / n);
            Store s;
            s.open(dir);
            s.checkpoint();
            std::cout << "rebuilt from " << s.recovery.replayed << " events. The old files are in "
                      << keep.filename().string() << "\n";
            return 0;
        }
        App app(st);
        app.open();
        int rc = 0;
        if (cmd == "verify") {
            auto& r = app.store.recovery;
            auto bad = app.store.vectors.validate();
            std::cout << "events in log: " << app.store.journal.events()
                      << "\nrecords repaired from the log: " << r.repaired
                      << "\nrecords that could not be repaired: " << r.unrepairable
                      << "\nunfinished bytes quarantined: " << r.quarantined
                      << "\nvector index problems: " << bad.size() << "\n";
            rc = r.unrepairable || !bad.empty();
        } else if (cmd == "log") {
            size_t n = argc > 2 ? std::stoul(argv[2]) : 20,
                   skip = app.store.journal.events() > n ? app.store.journal.events() - n : 0, i = 0;
            app.store.journal.scan(FileHeader::SIZE, [&](const JournalEntry& e) {
                if (i++ >= skip)
                    std::cout << "#" << e.seq << " " << EVENTS[static_cast<size_t>(e.type)] << " by user " << e.actor
                              << " on " << e.subject << (e.note.empty() ? "" : "  " + e.note) << "  (" << e.ops.size()
                              << " records)\n";
            });
        } else if (cmd == "search" && argc > 2) {
            auto e = app.model.embed(argv[2]);
            std::cout << "the network heard:";
            for (size_t i = 0; i < DIM; ++i)
                if (e.v[i] > 0.65f || e.v[i] < 0.35f)
                    std::cout << " " << ATTRIBUTES[i] << "=" << std::fixed << std::setprecision(2) << e.v[i];
            std::cout << "\n";
            for (auto& u : e.unknown)
                std::cout << "unknown word: " << u << "\n";
            auto r = app.search.search(e.v, 10, Metric::Cosine, parseMode(argc > 3 ? argv[3] : "exact"));
            for (auto& h : r.hits)
                std::cout << "  " << h.score << "  " << app.store.songs.get(h.song)->title << " - "
                          << app.store.artists.get(app.store.songs.get(h.song)->artist)->name << "\n";
            std::cout << modeName(r.used) << ", checked " << r.examined << " vectors in " << std::setprecision(4)
                      << r.ms << " ms" << (r.fallback.empty() ? "" : " (fell back: " + r.fallback + ")") << "\n";
        } else if (cmd == "benchmark") {
            for (auto& b : app.search.benchmark(10, 200)) {
                std::cout << std::setw(6) << modeName(b.mode);
                if (b.available)
                    std::cout << "  avg " << b.avgMs << " ms  checked " << b.avgExamined << "  recall@10 " << b.recall
                              << "  same order " << b.orderMatch << "  build " << b.buildMs << " ms\n";
                else
                    std::cout << "  not written yet\n";
            }
        } else
            rc = usage();
        app.stop();
        return rc;
    } catch (const ApiError& e) {
        std::cerr << e.what() << "\n";
    } catch (const std::exception& e) {
        std::cerr << e.what() << "\n";
    }
    return 1;
}

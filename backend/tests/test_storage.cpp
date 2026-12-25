// The storage engine: formats, atomicity, crash recovery, repair. Uses a throwaway folder.
#include "check.h"
#include "core/RequestQueue.h"
#include "core/Store.h"
using namespace sw;
static fs::path tmp;
static fs::path fresh(const char* n) {
    fs::path p = tmp / n;
    fs::remove_all(p);
    fs::create_directories(p);
    return p;
}
static uint32_t addUser(Store& s, const std::string& n) {
    Txn t(s, Event::Register, 0);
    User u;
    u.username = n;
    u.active = 1;
    uint32_t id = t.add(s.users, u);
    t.onCommit([&s, id] { s.indexUser(id); });
    t.commit();
    s.sync();
    return id;
}
static void poke(const fs::path& p, long at, char v) {
    std::fstream f(p, std::ios::binary | std::ios::in | std::ios::out);
    f.seekp(at);
    f.put(v);
}

int main() {
    tmp = fs::temp_directory_path() / "soundwave_test";
    SECTION("fields are little-endian and bounds-checked");
    {
        ByteWriter w;
        w.u32(0x01020304);
        w.f32(1.5f);
        w.text("héllo", 2);
        CHECK(w.out[0] == 4 && w.out[3] == 1);
        CHECK(w.out[8] == 'h' && w.out[9] == 0);
        ByteReader r(w.out);
        CHECK(r.u32() == 0x01020304 && r.f32() == 1.5f);
        bool threw = false;
        try {
            r.u64();
        } catch (const CorruptData&) {
            threw = true;
        }
        CHECK(threw);
    }
    SECTION("every record type encodes to its declared size");
    {
        auto ok = [](auto x) {
            ByteWriter w;
            x.encode(w);
            return w.out.size() == decltype(x)::SIZE;
        };
        CHECK(ok(User{}) && ok(Session{}) && ok(Genre{}) && ok(Artist{}) && ok(Album{}) && ok(Song{}) &&
              ok(Playlist{}) && ok(PlaylistItem{}) && ok(Link{}) && ok(Play{}));
        CHECK(ok(Conversation{}) && ok(Member{}) && ok(Message{}) && ok(Request{}) && ok(Reaction{}) && ok(Report{}) &&
              ok(Usage{}) && ok(Bill{}) && ok(SearchEntry{}) && ok(ArchiveEntry{}) && ok(VectorItem{}));
    }
    SECTION("record n sits at 64 + n * size");
    {
        auto d = fresh("offset");
        {
            Store s;
            s.open(d);
            for (int i = 0; i < 50; ++i)
                addUser(s, "u" + std::to_string(i));
        }
        Blob b = readAll(d / "users.bin");
        size_t slot = User::SIZE + 4;
        CHECK(b.size() == 64 + 50 * slot);
        ByteReader r(b.data() + 64 + 37 * slot, User::SIZE);
        CHECK(User::decode(r).username == "u37");
        CHECK(FileHeader::decode(b, "USER").count == 50);
    }
    SECTION("a change without commit leaves no trace");
    {
        auto d = fresh("rollback");
        Store s;
        s.open(d);
        addUser(s, "keep");
        try {
            Txn t(s, Event::Register, 0);
            User u;
            u.username = "ghost";
            u.active = 1;
            t.add(s.users, u);
            User k = *s.users.get(1);
            k.display = "changed";
            t.put(s.users, 1, k);
            t.addVector(1, Vec{}, 0);
            throw std::runtime_error("x");
        } catch (const std::runtime_error&) {
        }
        CHECK(s.users.count() == 1 && s.users.get(1)->display.empty() && s.vectors.size() == 0 &&
              s.vectors.table.count() == 0);
    }
    SECTION("killed after the log is written, before the tables: redone at start-up");
    {
        auto d = fresh("redo");
        {
            Store s;
            s.open(d);
            addUser(s, "one");
            s.checkpoint();
            addUser(s, "two");
        }
        fs::resize_file(d / "users.bin", 64 + User::SIZE + 4);
        Store s;
        s.open(d);
        CHECK(s.recovery.replayed == 1 && s.users.count() == 2 && s.users.get(2)->username == "two" &&
              s.userByName.find("two"));
    }
    SECTION("killed half way through a log entry: tail quarantined, nothing else lost");
    {
        auto d = fresh("torn");
        {
            Store s;
            s.open(d);
            addUser(s, "one");
            addUser(s, "two");
        }
        auto n = fs::file_size(d / "activity_log.bin");
        {
            std::ofstream f(d / "activity_log.bin", std::ios::binary | std::ios::app);
            f << "EVNT" << std::string(30, 'x');
        }
        Store s;
        s.open(d);
        CHECK(s.recovery.quarantined == 34 && s.users.count() == 2 && fs::file_size(d / "activity_log.bin") == n);
        bool q = false;
        for (auto& e : fs::directory_iterator(d))
            q |= e.path().string().find("quarantine") != std::string::npos;
        CHECK(q);
    }
    SECTION("damage in the middle of the log is refused, not guessed at");
    {
        auto d = fresh("rot");
        {
            Store s;
            s.open(d);
            for (int i = 0; i < 5; ++i)
                addUser(s, "u" + std::to_string(i));
        }
        poke(d / "activity_log.bin", 200, 'Z');
        auto n = fs::file_size(d / "activity_log.bin");
        std::string m;
        try {
            Store s;
            s.open(d);
        } catch (const CorruptData& e) {
            m = e.what();
        }
        CHECK(m.find("damaged at byte") != std::string::npos && fs::file_size(d / "activity_log.bin") == n);
    }
    SECTION("a damaged record is repaired from the log");
    {
        auto d = fresh("repair");
        {
            Store s;
            s.open(d);
            addUser(s, "one");
            addUser(s, "two");
            s.checkpoint();
        }
        poke(d / "users.bin", 64 + long(User::SIZE) + 4 + 2, '!');
        Store s;
        s.open(d);
        CHECK(s.recovery.repaired == 1 && s.recovery.unrepairable == 0 && s.users.get(2)->username == "two");
    }
    SECTION("a damaged header is reported by name");
    {
        auto d = fresh("header");
        {
            Store s;
            s.open(d);
        }
        poke(d / "songs.bin", 0, 'X');
        std::string m;
        try {
            Store s;
            s.open(d);
        } catch (const CorruptData& e) {
            m = e.what();
        }
        CHECK(m.find("songs.bin") != std::string::npos && m.find("magic") != std::string::npos);
    }
    SECTION("tables can be recreated from the log alone");
    {
        auto d = fresh("rebuild");
        {
            Store s;
            s.open(d);
            for (int i = 0; i < 20; ++i)
                addUser(s, "u" + std::to_string(i));
            s.checkpoint();
        }
        Blob before = readAll(d / "users.bin");
        fs::remove(d / "users.bin");
        fs::remove(d / "database_metadata.bin");
        {
            Store s;
            s.open(d);
            CHECK(s.users.count() == 20);
        }
        Blob after = readAll(d / "users.bin");
        CHECK(Blob(before.begin() + 64, before.end()) == Blob(after.begin() + 64, after.end()));
    }
    SECTION("on-disk index finds a record without loading the table");
    {
        auto d = fresh("index");
        {
            Store s;
            s.open(d);
            for (int i = 0; i < 300; ++i)
                addUser(s, "u" + std::to_string(i));
            s.checkpoint();
        }
        uint32_t row = 0;
        int reads = 0;
        CHECK(lookupIndex(d / "user_index.bin", "UIDX", fnv64("u123"), row, &reads) && row == 124 && reads <= 9);
        CHECK(!lookupIndex(d / "user_index.bin", "UIDX", fnv64("nobody"), row));
    }
    SECTION("vector slots are reused, ids are not");
    {
        auto d = fresh("vectors");
        Store s;
        s.open(d);
        auto add = [&](uint32_t song) {
            Txn t(s, Event::SongAdd, 0);
            Vec v;
            v.fill(.5f);
            uint32_t id = t.addVector(song, v, 0);
            t.commit();
            return id;
        };
        uint32_t a = add(1), b = add(2);
        {
            Txn t(s, Event::SongAdd, 0);
            t.removeVector(a);
            t.commit();
        }
        CHECK(!s.vectors.find(a) && s.vectors.find(b));
        uint32_t c = add(3);
        uint32_t slot = 0;
        CHECK(c == 3 && s.vectors.slotOf(c, slot) && slot == 1 && s.vectors.table.count() == 2 &&
              s.vectors.validate().empty());
    }
    SECTION("config: all changes or none, and it persists");
    {
        auto d = fresh("config");
        {
            Config c;
            c.open(d);
            c.update({{"upload_limit", 3}, {"app_mode", 1}});
            bool threw = false;
            try {
                c.update({{"upload_limit", 9}, {"app_mode", 7}});
            } catch (const ApiError&) {
                threw = true;
            }
            CHECK(threw && c[UploadLimit] == 3);
        }
        Config c;
        c.open(d);
        CHECK(c[UploadLimit] == 3 && c[AppMode] == 1);
    }
    SECTION("40 threads through one worker: no lost or duplicated ids, order kept");
    {
        auto d = fresh("queue");
        Store s;
        s.open(d);
        {
            RequestQueue q(s, 1024);
            q.start();
            std::vector<std::thread> ts;
            std::atomic<int> bad{0};
            for (int t = 0; t < 40; ++t)
                ts.emplace_back([&, t] {
                    uint32_t last = 0;
                    for (int i = 0; i < 50; ++i) {
                        uint32_t id = q.submit([&] {
                            Txn x(s, Event::Play, 0);
                            Play p;
                            p.user = static_cast<uint32_t>(t + 1);
                            p.song = static_cast<uint32_t>(i);
                            uint32_t r = x.add(s.plays, p);
                            x.commit();
                            return r;
                        });
                        if (id <= last) ++bad;
                        last = id;
                    }
                });
            for (auto& t : ts)
                t.join();
            CHECK(bad == 0 && s.plays.count() == 2000 && q.stats().processed == 2000);
        }
        Store again;
        again.open(d);
        std::vector<int> next(41, 0);
        bool ok = true;
        for (auto& p : again.plays.rows())
            ok &= static_cast<int>(p.song) == next[p.user]++;
        CHECK(again.plays.count() == 2000 && ok);
    }
    SECTION("a full queue refuses new work and drops nothing");
    {
        auto d = fresh("full");
        Store s;
        s.open(d);
        RequestQueue q(s, 4);
        std::vector<std::thread> ts;
        std::atomic<int> done{0}, refused{0};
        for (int i = 0; i < 12; ++i)
            ts.emplace_back([&] {
                try {
                    q.submit([&] { return ++done; });
                } catch (const ApiError& e) {
                    if (e.status == 503) ++refused;
                }
            });
        while (refused < 8)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        q.start();
        for (auto& t : ts)
            t.join();
        CHECK(done == 4 && refused == 8);
    }
    fs::remove_all(tmp);
    return finish();
}

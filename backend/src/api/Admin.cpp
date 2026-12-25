#include "api/App.h"

namespace sw {
void App::adminRoutes(httplib::Server& s) {
    auto settingsJson = [this] {
        json a = json::array();
        for (int i = 0; i < CfgCount; ++i) {
            auto& x = cfgSpec(i);
            a.push_back({{"key", x.key},
                         {"label", x.label},
                         {"help", x.help},
                         {"value", store.config[static_cast<Cfg>(i)]},
                         {"default", x.def},
                         {"min", x.min},
                         {"max", x.max}});
        }
        return json{{"settings", a}};
    };
    on(s, "GET", "/admin/config", Access::Admin, [settingsJson](Ctx&) { return settingsJson(); });
    on(s, "PUT", "/admin/config", Access::Admin, [this, settingsJson](Ctx& c) {
        std::vector<std::pair<std::string, int64_t>> ch;
        std::string note;
        if (c.body.empty()) throw badInput("Send at least one setting to change.");
        for (auto& [k, v] : c.body.items()) {
            if (!v.is_number_integer()) throw badInput(k + " must be a whole number.");
            ch.push_back({k, v.get<int64_t>()});
            note += (note.empty() ? "" : ", ") + k + "=" + v.dump();
        }
        return queue->submit([&] {
            store.config.update(ch);
            Txn t(store, Event::ConfigChange, c.user, 0, 0, note);
            t.commit();
            return settingsJson();
        });
    });
    on(s, "GET", "/admin/health", Access::Admin, [this](Ctx&) {
        auto q = queue->stats();
        auto& r = store.recovery;
        json logs = json::array();
        for (auto& l : store.recentLog())
            logs.push_back(l);
        return json{{"ok", store.healthy()},
                    {"uptimeSec", (nowMs() - store.startedMs) / 1000},
                    {"requests", requests_.load()},
                    {"queue",
                     {{"length", q.length},
                      {"capacity", q.capacity},
                      {"peak", q.peak},
                      {"processed", q.processed},
                      {"rejected", q.rejected},
                      {"batches", q.batches}}},
                    {"model", {{"ready", model.ready()}, {"problem", model.problem()}}},
                    {"startup",
                     {{"ms", r.ms},
                      {"replayedEvents", r.replayed},
                      {"repairedRecords", r.repaired},
                      {"unrepairableRecords", r.unrepairable},
                      {"quarantinedBytes", r.quarantined}}},
                    {"log", logs}};
    });
    on(s, "GET", "/admin/statistics", Access::Admin, [this](Ctx&) {
        ReadLock l(store.mutex);
        size_t users = 0, songs = 0, sim = 0, active = 0;
        for (auto& u : store.users.rows()) {
            users += u.active;
            sim += u.active && u.simulated;
        }
        for (auto& x : store.songs.rows())
            songs += x.active;
        {
            std::lock_guard<std::mutex> g(seenMutex_);
            for (uint64_t t : lastSeen_)
                active += t + 300000 > nowMs();
        }
        auto ca = model.cache.stats();
        uint64_t orig = 0, comp = 0;
        for (auto& a : store.archives.rows()) {
            orig += a.originalSize;
            comp += a.data.length;
        }
        auto& m = model.info();
        uint64_t n = searches_, look = ca.hits + ca.misses;
        return json{{"users", users},
                    {"simulatedUsers", sim},
                    {"activeUsers", active},
                    {"songs", songs},
                    {"embeddings", store.vectors.size()},
                    {"plays", store.plays.count()},
                    {"messages", store.messages.count()},
                    {"moodSearches", n},
                    {"avgSearchMs", n ? json(double(searchMicros_) / 1000 / double(n)) : json(nullptr)},
                    {"cache",
                     {{"entries", ca.entries},
                      {"hits", ca.hits},
                      {"misses", ca.misses},
                      {"hitRate", look ? json(double(ca.hits) / double(look)) : json(nullptr)}}},
                    {"compression",
                     {{"snapshots", store.archives.count()},
                      {"originalBytes", orig},
                      {"compressedBytes", comp},
                      {"ratio", comp ? json(double(orig) / double(comp)) : json(nullptr)}}},
                    {"model",
                     {{"inputs", model.net().inputs()},
                      {"hidden", model.net().hidden()},
                      {"outputs", DIM},
                      {"vocabulary", model.text().vocabulary().size()},
                      {"trainSamples", m.trainSamples},
                      {"valSamples", m.valSamples},
                      {"valLoss", m.valLoss},
                      {"valMeanAbsError", m.valMae},
                      {"epochs", m.epochs}}}};
    });
    on(s, "GET", "/admin/database", Access::Admin, [this](Ctx&) {
        ReadLock l(store.mutex);
        json f = json::array();
        uint64_t total = 0;
        auto size = [&](const char* n) {
            std::error_code e;
            auto x = fs::file_size(store.dir / n, e);
            return e ? uint64_t(0) : uint64_t(x);
        };
        for (ITable* t : store.tables()) {
            uint64_t b = size(t->name().c_str());
            total += b;
            f.push_back({{"file", t->name()},
                         {"kind", "records"},
                         {"records", t->count()},
                         {"recordBytes", t->recordSize()},
                         {"bytes", b}});
        }
        for (auto* n :
             {"activity_log.bin", "text_heap.bin", "compressed_archive.bin", "config.bin", "model_weights.bin",
              "embedding_cache.bin", "vector_index.bin", "user_index.bin", "song_index.bin", "database_metadata.bin"}) {
            uint64_t b = size(n);
            total += b;
            f.push_back({{"file", n},
                         {"kind", std::string(n) == "activity_log.bin" ? "append-only log" : "whole file"},
                         {"bytes", b}});
        }
        json bad = json::array();
        for (auto& x : store.vectors.validate())
            bad.push_back(x);
        return json{{"files", f},
                    {"totalBytes", total},
                    {"events", store.journal.events()},
                    {"problems", bad},
                    {"idIndex", {{"entries", store.vectors.size()}, {"height", store.vectors.indexHeight()}}},
                    {"usernames",
                     {{"entries", store.userByName.size()},
                      {"buckets", store.userByName.buckets()},
                      {"collisions", store.userByName.collisions()},
                      {"loadFactor", store.userByName.loadFactor()}}},
                    {"bloom", {{"bits", store.nameFilter->bitCount()}, {"hashes", store.nameFilter->hashCount()}}}};
    });
    on(s, "GET", "/admin/structures", Access::Admin, [](Ctx&) {
        json a = json::array();
        for (auto& d : dsaTable()) {
            const char* st = d.state() == DsaState::Student      ? "student"
                             : d.state() == DsaState::TestDouble ? "test-double"
                             : d.state() == DsaState::StandIn    ? "stand-in"
                                                                 : "locked";
            a.push_back({{"number", d.number},
                         {"name", d.name},
                         {"file", d.file},
                         {"feature", d.feature},
                         {"usedIn", d.where},
                         {"state", st}});
        }
        return json{{"structures", a}};
    });
    on(s, "POST", "/admin/benchmark", Access::Admin, [this](Ctx&) {  // runs now, on the real vectors
        ReadLock l(store.mutex);
        json a = json::array();
        for (auto& b : search.benchmark(10, 200)) {
            json j = {{"mode", modeName(b.mode)}, {"available", b.available}};
            if (b.available) {
                j["avgMs"] = b.avgMs;
                j["avgChecked"] = b.avgExamined;
                j["recallAt10"] = b.recall;
                j["sameOrder"] = b.orderMatch;
                j["buildMs"] = b.buildMs;
            }
            a.push_back(j);
        }
        return json{{"vectors", store.vectors.size()},
                    {"queries", std::min<size_t>(200, store.vectors.size())},
                    {"results", a}};
    });
    on(s, "GET", "/admin/reports", Access::Admin, [this](Ctx&) {
        ReadLock l(store.mutex);
        json a = json::array();
        for (uint32_t i = static_cast<uint32_t>(store.reports.count()); i >= 1; --i) {
            auto& r = *store.reports.get(i);
            a.push_back({{"id", i},
                         {"open", r.state == 1},
                         {"reason", r.reason},
                         {"atMs", r.atMs},
                         {"reporter", store.users.get(r.reporter)->username},
                         {"target", store.users.get(r.target)->username}});
        }
        return json{{"reports", a}};
    });
    on(s, "POST", "/admin/reports/:id/resolve", Access::Admin, [this](Ctx& c) {
        uint32_t id = c.id();
        return queue->submit([&] {
            auto* r = store.reports.get(id);
            if (!r) throw notFound("That report");
            Report x = *r;
            x.state = 2;
            Txn t(store, Event::Report, c.user, id, 0, "resolved");
            t.put(store.reports, id, x);
            t.commit();
            return json{{"ok", true}};
        });
    });

    auto importView = [this] {
        auto r = importer.report();
        return json{{"state", r.state},   {"total", r.total},           {"done", r.done},  {"added", r.added},
                    {"failed", r.failed}, {"duplicates", r.duplicates}, {"error", r.error}};
    };
    on(s, "GET", "/admin/import", Access::Admin, [importView](Ctx&) { return importView(); });
    on(s, "POST", "/admin/import", Access::Admin, [this, importView](Ctx&) {
        if (!importer.tryStart()) throw ApiError(409, "already_running", "An import is already running.");
        if (importThread_.joinable()) importThread_.join();
        importThread_ = std::thread([this] {
            importer.run(store, search, model, settings.seedDir, [this](std::function<void()> f) {
                queue->submit([&] {
                    f();
                    return true;
                });
            });
        });
        return importView();
    });
    on(s, "POST", "/admin/import/cancel", Access::Admin, [this, importView](Ctx&) {
        importer.cancel();
        return importView();
    });

    on(s, "GET", "/admin/test-mode", Access::Admin, [this](Ctx&) {
        return json{{"running", simRunning_.load()}, {"actions", simActions_.load()}, {"refused", simErrors_.load()}};
    });
    on(s, "POST", "/admin/test-mode", Access::Admin, [this](Ctx& c) {
        uint32_t n = c.num("users"), sec = c.num("seconds");
        if (n < 1 || n > 100 || sec < 1 || sec > 300) throw badInput("Use 1 to 100 fake users for 1 to 300 seconds.");
        if (simRunning_.exchange(true)) throw ApiError(409, "already_running", "Test mode is already running.");
        if (simThread_.joinable()) simThread_.join();
        simStop_ = false;
        simActions_ = simErrors_ = 0;
        simThread_ = std::thread([=] {
            try {
                simulate(static_cast<int>(n), static_cast<int>(sec));
            } catch (const std::exception& e) {
                store.log(std::string("test mode stopped: ") + e.what());
            }
            simRunning_ = false;
        });
        return json{{"running", true}};
    });
    on(s, "DELETE", "/admin/test-mode", Access::Admin, [this](Ctx&) {
        simStop_ = true;
        return json{{"ok", true}};
    });
}

// Fake listeners for the demo: labelled as simulated everywhere, and nobody can sign in as them.
void App::simulate(int n, int seconds) {
    std::vector<uint32_t> ids;
    {
        ReadLock l(store.mutex);
        for (uint32_t i = 1; i <= store.users.count() && ids.size() < static_cast<size_t>(n); ++i)
            if (store.users.get(i)->simulated && store.users.get(i)->active) ids.push_back(i);
    }
    while (ids.size() < static_cast<size_t>(n))
        ids.push_back(queue->submit([&] {
            User u;
            std::string k = std::to_string(store.users.count() + 1);
            u.username = "sim_listener_" + k;
            u.display = "Test listener " + k;
            u.active = 1;
            u.simulated = 1;
            u.activity = Private;
            u.createdMs = nowMs();
            Txn t(store, Event::Register, 0, 0, 0, "simulated");
            uint32_t id = t.add(store.users, u);
            t.subject(id);
            t.onCommit([this, id] { store.indexUser(id); });
            t.commit();
            return id;
        }));
    uint64_t end = nowMs() + static_cast<uint64_t>(seconds) * 1000;
    std::vector<std::thread> ts;
    for (uint32_t me : ids)
        ts.emplace_back([this, me, end, &ids] {
            std::mt19937 rng(me * 7919 + static_cast<uint32_t>(nowMs()));
            while (nowMs() < end && !simStop_) {
                try {
                    queue->submit([&] {
                        uint32_t songs = static_cast<uint32_t>(store.songs.count());
                        if (!songs) return false;
                        uint32_t song = rng() % songs + 1;
                        if (!canHear(song, me)) return false;
                        uint32_t what = rng() % 10;
                        if (what < 6) {
                            Txn t(store, Event::Play, me, song);
                            Play p;
                            p.user = me;
                            p.song = song;
                            p.atMs = nowMs();
                            p.playedMs = 30000;
                            uint32_t id = t.add(store.plays, p);
                            t.onCommit([this, id] { store.indexPlay(id); });
                            t.commit();
                        } else if (what < 9) {
                            bool on = !store.linked(LikeSong, me, song);
                            Txn t(store, on ? Event::Like : Event::Unlike, me, song);
                            t.setLink(LikeSong, me, song, on);
                            t.commit();
                        } else {
                            uint32_t o = ids[rng() % ids.size()];
                            if (o == me) return false;
                            Txn t(store, Event::Follow, me, o);
                            t.setLink(FollowUser, me, o, true);
                            t.commit();
                        }
                        return true;
                    });
                    ++simActions_;
                } catch (const std::exception&) {
                    ++simErrors_;
                }
                std::this_thread::sleep_for(std::chrono::milliseconds(100 + rng() % 400));
            }
        });
    for (auto& t : ts)
        t.join();
}
}  // namespace sw

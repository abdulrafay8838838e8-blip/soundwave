#pragma once
// Shared state and helpers for every API module.
#include <httplib.h>
#include <json.hpp>
#include <set>
#include "core/RequestQueue.h"
#include "embedding/Embedding.h"
#include "search/SearchEngine.h"

namespace sw {
using json = nlohmann::json;
using ReadLock = std::shared_lock<std::shared_mutex>;

enum class Access { Anyone, SignedIn, Admin };

struct Settings {  // from environment variables; see .env.example
    std::string host = "0.0.0.0", dataDir = "data", seedDir = "seed", origin, adminUser, adminPassword;
    int port = 8080;
    size_t queueCapacity = 1024;
    static Settings fromEnv();
};

struct Ctx {
    const httplib::Request& req;
    httplib::Response& res;
    uint32_t user = 0;
    bool admin = false;
    uint32_t session = 0;
    json body = json::object();
    uint32_t id(const char* name = "id") const;  // path parameter
    std::string q(const char* name, const std::string& def = "") const {
        return req.has_param(name) ? req.get_param_value(name) : def;
    }
    int qInt(const char* name, int def, int lo, int hi) const;
    std::string str(const char* key, size_t minLen, size_t maxLen,
                    const char* label) const;  // trimmed, validated text from the body
    uint32_t num(const char* key) const;
    bool flag(const char* key, bool def) const;
};

struct Room {
    std::string code, name;
    uint32_t host = 0;
    bool open = false;
    uint64_t createdMs = 0;
    std::vector<uint32_t> members;
    struct Entry {
        uint32_t song, by;
        uint64_t order;
        std::set<uint32_t> votes;
    };
    std::vector<Entry> queue;
    uint32_t song = 0;
    bool playing = false;
    uint64_t positionMs = 0, changedMs = 0, orders = 0, revision = 0;
};

class Importer {  // Room 2: the music bulk loader
public:
    struct Report {
        std::string state = "idle";
        size_t total = 0, done = 0, added = 0;
        std::vector<std::string> failed, duplicates;
        std::string error;
    };
    using Submit = std::function<void(std::function<void()>)>;
    void run(Store& s, SearchEngine& e, const Embedding& m, const fs::path& seedDir, const Submit& submit);
    void cancel() { cancel_ = true; }
    Report report() const {
        std::lock_guard<std::mutex> l(m_);
        return r_;
    }
    bool tryStart() {
        std::lock_guard<std::mutex> l(m_);
        if (r_.state == "running") return false;
        r_ = {};
        r_.state = "running";
        cancel_ = false;
        return true;
    }

private:
    mutable std::mutex m_;
    Report r_;
    std::atomic<bool> cancel_{false};
};

struct AudioInfo {
    uint8_t format;
    uint32_t durationMs;
    const char* mime;
};
AudioInfo inspectAudio(const std::string& bytes);  // reads the real format; throws ApiError if it is not playable audio
std::string sha256(const std::string& s);          // raw 32 bytes
std::string hex(const std::string& raw);
std::string randomBytes(size_t n);
std::string lower(std::string s);

class App {
public:
    explicit App(Settings s);
    ~App();
    void open();
    void routes(httplib::Server& srv);
    void stop();

    Settings settings;
    Store store;
    Embedding model;
    SearchEngine search{store.vectors};
    std::unique_ptr<RequestQueue> queue;
    Importer importer;
    std::vector<std::shared_ptr<Room>> rooms;  // guarded by store.mutex, changed only on the worker

    // --- views (caller holds a read lock or runs on the worker) ---
    json songJson(uint32_t id, uint32_t viewer) const;
    json songList(const std::vector<uint32_t>& ids, uint32_t viewer) const;
    json artistJson(uint32_t id) const;
    json albumJson(uint32_t id) const;
    json userJson(uint32_t id, uint32_t viewer) const;
    json playlistJson(uint32_t id, uint32_t viewer) const;
    bool canHear(uint32_t song, uint32_t viewer) const;
    bool canSeeProfile(uint32_t target, uint32_t viewer) const;
    bool canSeeActivity(uint32_t target, uint32_t viewer) const;
    bool canSeePlaylist(uint32_t playlist, uint32_t viewer) const;
    bool canEditPlaylist(uint32_t playlist, uint32_t user) const;
    bool blocked(uint32_t a, uint32_t b) const {
        return store.linked(BlockUser, a, b) || store.linked(BlockUser, b, a);
    }
    const Song& needSong(uint32_t id, uint32_t viewer) const;
    const User& needUser(uint32_t id, uint32_t viewer) const;
    std::vector<uint32_t> playlistSongs(uint32_t playlist, std::vector<uint32_t>* itemIds = nullptr) const;
    std::vector<uint32_t> trending(size_t n, uint32_t viewer) const;
    std::vector<uint32_t> relatedArtists(uint32_t artist, size_t n) const;
    bool tasteOf(uint32_t user, Vec& out) const;  // false when there is nothing to go on yet
    struct Ranked {
        uint32_t song;
        float score, similarity;
        std::vector<std::string> why;
    };
    std::vector<Ranked> rank(const std::vector<Hit>& hits, uint32_t viewer, size_t n, bool diversify,
                             const Vec* query = nullptr) const;

    // --- rules ---
    json allowance(uint32_t user, Limit l) const;
    json spend(Txn& t, uint32_t user, Limit l);  // counts one use or throws 429
    std::string ticket(uint32_t song, uint32_t user) const;

private:
    using Handler = std::function<json(Ctx&)>;
    void on(httplib::Server& s, const char* method, const std::string& path, Access a, Handler h);
    void handle(const httplib::Request& req, httplib::Response& res, Access a, const Handler& h, bool mutates);
    void cors(const httplib::Request& req, httplib::Response& res) const;
    void authRoutes(httplib::Server&);
    void catalogueRoutes(httplib::Server&);
    void libraryRoutes(httplib::Server&);
    void playlistRoutes(httplib::Server&);
    void socialRoutes(httplib::Server&);
    void messageRoutes(httplib::Server&);
    void discoveryRoutes(httplib::Server&);
    void roomRoutes(httplib::Server&);
    void adminRoutes(httplib::Server&);
    void billingRoutes(httplib::Server&);
    void audioRoutes(httplib::Server&);
    void ensureAdmin();
    void simulate(int users, int seconds);

    std::string secret_;  // signs audio links; new on every start
    std::thread importThread_, simThread_;
    std::atomic<bool> simStop_{false}, simRunning_{false};
    std::atomic<uint64_t> simActions_{0}, simErrors_{0};
    std::atomic<uint64_t> requests_{0}, searches_{0}, searchMicros_{0};
    std::mutex loginMutex_;
    HashTable<std::string, std::vector<uint64_t>> failedLogins_;
    std::vector<uint64_t> lastSeen_;
    mutable std::mutex seenMutex_;
    std::mutex visitorMutex_;
    HashTable<std::string, std::pair<uint64_t, int>> visitors_;  // address -> (window start, tries)
    int lockFd_ = -1;
};

}  // namespace sw

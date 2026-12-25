#pragma once
// Room 4. Exact search checks every live vector. The KD-tree, ball tree and graph indexes
// are the students' (backend/include/student); any missing or stale index falls back to
// exact search, and the reply says so.
#include <chrono>
#include <functional>
#include "search/Neighbour.h"
#include "storage/VectorDB.h"

namespace sw {

enum class Mode { Exact, KD, Ball, Graph };
enum class Metric { Cosine, Euclidean };
struct Hit {
    uint32_t song;
    uint32_t vector;
    float score;
};  // higher is closer, for both metrics
struct SearchResult {
    std::vector<Hit> hits;
    size_t examined = 0;
    double ms = 0;
    Mode used = Mode::Exact;
    std::string fallback;
};
using SongFilter = std::function<bool(uint32_t song)>;

const char* modeName(Mode m);
Mode parseMode(const std::string& s);

class SearchEngine {
public:
    explicit SearchEngine(const VectorDB& db) : db_(db) {}
    SearchResult search(const Vec& q, size_t k, Metric metric, Mode mode, const SongFilter& allow = nullptr) const;
    void rebuild();  // builds whichever indexes exist; exclusive access needed
    struct BuildInfo {
        Mode mode;
        bool available;
        double ms;
    };
    std::vector<BuildInfo> builds() const { return builds_; }
    size_t indexed() const { return songOfRow_.size(); }

    // Recall@K and cost of each mode against exact search, measured now on the stored vectors.
    struct Bench {
        Mode mode;
        bool available;
        double avgMs, avgExamined, recall, orderMatch, buildMs;
    };
    std::vector<Bench> benchmark(size_t k, size_t queries) const;

private:
    SearchResult exact(const Vec& q, size_t k, Metric metric, const SongFilter& allow) const;
    const VectorDB& db_;
    std::vector<float> matrix_;
    std::vector<uint32_t> songOfRow_, vectorOfRow_;
    uint64_t builtFor_ = ~0ull;
    std::vector<BuildInfo> builds_;
#ifdef SW_HAS_KDANN
    KDANN kd_;
#endif
#ifdef SW_HAS_BALLANN
    BallANN ball_;
#endif
#ifdef SW_HAS_GRAPHANN
    GraphANN graph_;
#endif
};

}  // namespace sw

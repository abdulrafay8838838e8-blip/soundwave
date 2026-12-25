#include "search/SearchEngine.h"
#include <random>
#include "core/Error.h"

namespace sw {
using Clock = std::chrono::steady_clock;
static double since(Clock::time_point t) {
    return std::chrono::duration<double, std::milli>(Clock::now() - t).count();
}

const char* modeName(Mode m) {
    switch (m) {
        case Mode::KD:
            return "kd";
        case Mode::Ball:
            return "ball";
        case Mode::Graph:
            return "graph";
        default:
            return "exact";
    }
}
Mode parseMode(const std::string& s) {
    if (s.empty() || s == "exact") return Mode::Exact;
    if (s == "kd") return Mode::KD;
    if (s == "ball") return Mode::Ball;
    if (s == "graph") return Mode::Graph;
    throw badInput("Search mode must be exact, kd, ball or graph.");
}

SearchResult SearchEngine::exact(const Vec& q, size_t k, Metric metric, const SongFilter& allow) const {
    SearchResult r;
    auto t0 = Clock::now();
    Vec uq = unit(q);
    std::vector<Hit> all;
    for (auto& it : db_.items()) {
        if (!it.status || (allow && !allow(it.song))) continue;
        ++r.examined;
        float s;
        if (metric == Metric::Cosine) {
            Vec u = unit(it.v);
            s = 0;
            for (size_t i = 0; i < DIM; ++i)
                s += uq[i] * u[i];
        } else
            s = 1.0f / (1.0f + euclidean(q, it.v));
        all.push_back({it.song, it.id, s});
    }
    sortArray(all,
              [](const Hit& a, const Hit& b) { return a.score > b.score || (a.score == b.score && a.song < b.song); });
    if (all.size() > k) all.resize(k);
    r.hits = std::move(all);
    r.ms = since(t0);
    return r;
}

SearchResult SearchEngine::search(const Vec& q, size_t k, Metric metric, Mode mode, const SongFilter& allow) const {
    if (mode == Mode::Exact) return exact(q, k, metric, allow);
    std::string why;
    std::vector<Neighbour> found;
    size_t examined = 0;
    bool ran = false;
    auto t0 = Clock::now();
    if (metric != Metric::Cosine)
        why = "tree and graph indexes are built for cosine similarity";
    else if (builtFor_ != db_.revision())
        why = "the index is out of date and is being rebuilt";
    else {
        Vec u = unit(q);
        (void)u;
        size_t want = allow ? k * 3 : k;
        (void)want;  // over-fetch, then filter
        why = std::string("the ") + modeName(mode) + " index has not been written yet";
        if (mode == Mode::KD) {
            found = kd_.query(u.data(), want, examined);
            ran = true;
        }
        if (mode == Mode::Ball) {
            found = ball_.query(u.data(), want, examined);
            ran = true;
        }
        if (mode == Mode::Graph) {
            found = graph_.query(u.data(), want, examined);
            ran = true;
        }
    }
    if (!ran) {
        SearchResult r = exact(q, k, metric, allow);
        r.fallback = why;
        return r;
    }
    SearchResult r;
    r.used = mode;
    r.examined = examined;
    for (auto& n : found) {
        if (n.index >= songOfRow_.size() || (allow && !allow(songOfRow_[n.index]))) continue;
        r.hits.push_back({songOfRow_[n.index], vectorOfRow_[n.index],
                          1 - n.distance * n.distance / 2});  // unit vectors: cos = 1 - d^2/2
        if (r.hits.size() == k) break;
    }
    r.ms = since(t0);
    if (r.hits.size() < k && r.hits.size() < songOfRow_.size() / 2) {
        SearchResult e = exact(q, k, metric, allow);
        if (e.hits.size() > r.hits.size()) {
            e.fallback = "the index returned too few allowed songs";
            return e;
        }
    }
    return r;
}

void SearchEngine::rebuild() {
    matrix_.clear();
    songOfRow_.clear();
    vectorOfRow_.clear();
    for (auto& it : db_.items())
        if (it.status) {
            Vec u = unit(it.v);
            matrix_.insert(matrix_.end(), u.begin(), u.end());
            songOfRow_.push_back(it.song);
            vectorOfRow_.push_back(it.id);
        }
    size_t n = songOfRow_.size();
    kd_.build(matrix_.data(), n, DIM);
    ball_.build(matrix_.data(), n, DIM);
    graph_.build(matrix_.data(), n, DIM);
    builtFor_ = db_.revision();
}

// Real song vectors first. Beyond those, each extra one is a random song with noise added, which
// keeps the clusters a real catalogue has. The reply says how many were made up.
std::vector<SearchEngine::Bench> SearchEngine::benchmark(std::vector<Vec> vectors, size_t size, size_t k,
                                                         size_t queries) {
    std::vector<Bench> out;
    if (vectors.empty()) return out;
    std::mt19937 rng(7);
    std::normal_distribution<float> noise(0, 0.12f);
    auto near = [&](size_t i) {
        Vec v = vectors[i];
        for (float& f : v)
            f = std::min(1.0f, std::max(0.0f, f + noise(rng)));
        return v;
    };
    size_t real = vectors.size();
    while (vectors.size() < size)
        vectors.push_back(near(rng() % real));
    std::vector<float> matrix, asked;
    for (auto& v : vectors) {
        Vec u = unit(v);
        matrix.insert(matrix.end(), u.begin(), u.end());
    }
    for (size_t i = 0; i < queries; ++i) {
        Vec u = unit(near(rng() % real));
        asked.insert(asked.end(), u.begin(), u.end());
    }
    const size_t n = vectors.size();
    KDANN kd;
    BallANN ball;
    GraphANN graph;
    std::vector<std::vector<Neighbour>> truth;
    auto measure = [&](Mode mode, auto build, auto query) {
        Bench b{mode, 0, 0, 0, 0, 0};
        auto t = Clock::now();
        build();
        b.buildMs = since(t);
        for (size_t i = 0; i < queries; ++i) {
            size_t examined = 0;
            t = Clock::now();
            std::vector<Neighbour> r = query(&asked[i * DIM], examined);
            b.avgMs += since(t) / double(queries);
            b.avgExamined += double(examined) / double(queries);
            if (mode == Mode::Exact) truth.push_back(r);
            double both = 0, same = 0, c = double(truth[i].size() * queries);
            for (size_t x = 0; x < truth[i].size(); ++x) {
                for (auto& h : r)
                    both += h.index == truth[i][x].index;
                same += x < r.size() && r[x].index == truth[i][x].index;
            }
            b.recall += both / c;
            b.orderMatch += same / c;
        }
        out.push_back(b);
    };
    measure(
        Mode::Exact, [] {},
        [&](const float* q, size_t& examined) {
            TopK best(k);
            for (size_t i = 0; i < n; ++i)
                best.offer(static_cast<uint32_t>(i), squaredDistance(q, &matrix[i * DIM], DIM));
            examined = n;
            return best.sorted();
        });
    measure(
        Mode::KD, [&] { kd.build(matrix.data(), n, DIM); },
        [&](const float* q, size_t& e) { return kd.query(q, k, e); });
    measure(
        Mode::Ball, [&] { ball.build(matrix.data(), n, DIM); },
        [&](const float* q, size_t& e) { return ball.query(q, k, e); });
    measure(
        Mode::Graph, [&] { graph.build(matrix.data(), n, DIM); },
        [&](const float* q, size_t& e) { return graph.query(q, k, e); });
    return out;
}

}  // namespace sw

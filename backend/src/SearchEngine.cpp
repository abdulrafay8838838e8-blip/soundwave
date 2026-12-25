#include "search/SearchEngine.h"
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
#ifdef SW_HAS_KDANN
        if (mode == Mode::KD) {
            found = kd_.query(u.data(), want, examined);
            ran = true;
        }
#endif
#ifdef SW_HAS_BALLANN
        if (mode == Mode::Ball) {
            found = ball_.query(u.data(), want, examined);
            ran = true;
        }
#endif
#ifdef SW_HAS_GRAPHANN
        if (mode == Mode::Graph) {
            found = graph_.query(u.data(), want, examined);
            ran = true;
        }
#endif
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
    builds_.clear();
    for (auto& it : db_.items())
        if (it.status) {
            Vec u = unit(it.v);
            matrix_.insert(matrix_.end(), u.begin(), u.end());
            songOfRow_.push_back(it.song);
            vectorOfRow_.push_back(it.id);
        }
    [[maybe_unused]] size_t n = songOfRow_.size();
    [[maybe_unused]] Clock::time_point t;
#ifdef SW_HAS_KDANN
    t = Clock::now();
    kd_.build(matrix_.data(), n, DIM);
    builds_.push_back({Mode::KD, true, since(t)});
#else
    builds_.push_back({Mode::KD, false, 0});
#endif
#ifdef SW_HAS_BALLANN
    t = Clock::now();
    ball_.build(matrix_.data(), n, DIM);
    builds_.push_back({Mode::Ball, true, since(t)});
#else
    builds_.push_back({Mode::Ball, false, 0});
#endif
#ifdef SW_HAS_GRAPHANN
    t = Clock::now();
    graph_.build(matrix_.data(), n, DIM);
    builds_.push_back({Mode::Graph, true, since(t)});
#else
    builds_.push_back({Mode::Graph, false, 0});
#endif
    builtFor_ = db_.revision();
}

std::vector<SearchEngine::Bench> SearchEngine::benchmark(size_t k, size_t queries) const {
    std::vector<Bench> out;
    std::vector<Vec> qs;
    for (auto& it : db_.items())
        if (it.status && qs.size() < queries) {  // stored songs, nudged so they are not exact hits
            Vec v = it.v;
            for (size_t i = 0; i < DIM; ++i)
                v[i] = std::min(1.0f, std::max(0.0f, v[i] + (i % 2 ? 0.07f : -0.07f)));
            qs.push_back(v);
        }
    if (qs.empty()) return out;
    std::vector<SearchResult> truth;
    for (auto& q : qs)
        truth.push_back(exact(q, k, Metric::Cosine, nullptr));
    for (Mode m : {Mode::Exact, Mode::KD, Mode::Ball, Mode::Graph}) {
        Bench b{m, true, 0, 0, 0, 0, 0};
        for (auto& i : builds_)
            if (i.mode == m) {
                b.available = i.available;
                b.buildMs = i.ms;
            }
        if (b.available)
            for (size_t i = 0; i < qs.size(); ++i) {
                SearchResult r = search(qs[i], k, Metric::Cosine, m);
                size_t both = 0, same = 0;
                for (size_t x = 0; x < truth[i].hits.size(); ++x) {
                    for (auto& h : r.hits)
                        both += h.song == truth[i].hits[x].song;
                    same += x < r.hits.size() && r.hits[x].song == truth[i].hits[x].song;
                }
                double n = double(std::max<size_t>(1, truth[i].hits.size())), c = double(qs.size());
                b.avgMs += r.ms / c;
                b.avgExamined += double(r.examined) / c;
                b.recall += double(both) / n / c;
                b.orderMatch += double(same) / n / c;
            }
        out.push_back(b);
    }
    return out;
}

}  // namespace sw

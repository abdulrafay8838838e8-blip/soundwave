#pragma once
// Graph index. Own code: a "navigable small world" graph, the single-layer idea behind HNSW.
//
// Rows are added one at a time, each linked both ways to its nearest rows already in the graph.
// Early links end up as long-distance shortcuts and later ones as local streets. A query starts at a
// few fixed rows and keeps walking to the nearest unvisited neighbour, holding on to the best BEAM
// rows, and stops when nothing nearer is left. Approximate: it can miss a neighbour, but it looks at
// a small part of the rows.
#include <algorithm>
#include <cstdint>
#include <vector>
#include "search/Neighbour.h"
#include "structures/TopK.h"
namespace sw {
class GraphANN {
public:
    void build(const float* rows, size_t n, size_t dim) {
        dim_ = dim;
        data_.assign(rows, rows + n * dim);
        links_.assign(n, {});
        for (size_t i = 1; i < n; ++i) {
            size_t ignored = 0;
            for (auto& near : walk(&data_[i * dim_], i, LINKS, BEAM, ignored)) {
                links_[i].push_back(near.index);
                links_[near.index].push_back(static_cast<uint32_t>(i));
                if (links_[near.index].size() > MAX_LINKS) trim(near.index);
            }
        }
    }
    std::vector<Neighbour> query(const float* q, size_t k, size_t& examined) const {
        examined = 0;
        return k ? walk(q, links_.size(), k, std::max(BEAM, k * 2), examined) : std::vector<Neighbour>();
    }

private:
    static constexpr size_t LINKS = 12, MAX_LINKS = 32, BEAM = 64, STARTS = 3;
    std::vector<Neighbour> walk(const float* q, size_t limit, size_t k, size_t beam, size_t& examined) const {
        if (!limit) return {};
        struct Nearer {
            bool operator()(const Neighbour& a, const Neighbour& b) const { return a.distance < b.distance; }
        };
        std::vector<char> seen(links_.size(), 0);
        Heap<Neighbour, Nearer> toVisit;
        TopK best(beam);
        auto look = [&](uint32_t i) {
            if (seen[i]) return;
            seen[i] = 1;
            ++examined;
            float d = squaredDistance(q, &data_[i * dim_], dim_);
            if (best.offer(i, d)) toVisit.push({i, d});
        };
        for (size_t s = 0; s < STARTS; ++s)
            look(static_cast<uint32_t>(s * limit / STARTS));
        while (!toVisit.empty()) {
            Neighbour n = toVisit.pop();
            if (best.full() && n.distance > best.worst()) break;
            for (uint32_t next : links_[n.index])
                look(next);
        }
        auto out = best.sorted();
        if (out.size() > k) out.resize(k);
        return out;
    }
    void trim(uint32_t i) {  // keep the nearest links, plus the oldest few as shortcuts
        auto& l = links_[i];
        const float* me = &data_[i * dim_];
        std::stable_sort(l.begin() + 4, l.end(), [&](uint32_t a, uint32_t b) {
            return squaredDistance(me, &data_[a * dim_], dim_) < squaredDistance(me, &data_[b * dim_], dim_);
        });
        l.resize(MAX_LINKS - 4);
    }
    size_t dim_ = 0;
    std::vector<float> data_;
    std::vector<std::vector<uint32_t>> links_;
};
}  // namespace sw

#pragma once
// Ball tree index. Own code.
//
// Every node is a ball: a centre, and a radius that reaches its farthest row. No row inside can be
// nearer to the query than (distance to centre - radius), so a ball that can't beat the worst of the
// k best so far is skipped whole. Exact like the KD-tree, and it copes better with many dimensions.
#include <algorithm>
#include <cmath>
#include <vector>
#include "search/Neighbour.h"
#include "structures/TopK.h"
namespace sw {
class BallANN {
public:
    void build(const float* rows, size_t n, size_t dim) {
        dim_ = dim;
        data_.assign(rows, rows + n * dim);
        order_.resize(n);
        for (size_t i = 0; i < n; ++i)
            order_[i] = static_cast<uint32_t>(i);
        nodes_.clear();
        centres_.clear();
        if (n) split(0, n);
    }
    std::vector<Neighbour> query(const float* q, size_t k, size_t& examined) const {
        examined = 0;
        TopK best(k);
        if (!nodes_.empty() && k) visit(0, distance(q, 0), q, best, examined);
        return best.sorted();
    }

private:
    static constexpr size_t LEAF = 8;
    struct Node {
        size_t from, to;
        int left = -1, right = -1;
        float radius = 0;
    };
    const float* row(size_t i) const { return &data_[order_[i] * dim_]; }
    float distance(const float* q, int id) const {
        return std::sqrt(squaredDistance(q, &centres_[static_cast<size_t>(id) * dim_], dim_));
    }
    size_t farthest(const float* p, size_t from, size_t to) const {
        size_t far = from;
        float best = -1;
        for (size_t i = from; i < to; ++i) {
            float d = squaredDistance(p, row(i), dim_);
            if (d > best) {
                best = d;
                far = i;
            }
        }
        return far;
    }
    int split(size_t from, size_t to) {
        int me = static_cast<int>(nodes_.size());
        nodes_.push_back(Node{from, to});
        std::vector<float> c(dim_, 0);
        for (size_t i = from; i < to; ++i)
            for (size_t d = 0; d < dim_; ++d)
                c[d] += row(i)[d] / static_cast<float>(to - from);
        centres_.insert(centres_.end(), c.begin(), c.end());
        size_t a = farthest(c.data(), from, to);
        float radius = std::sqrt(squaredDistance(c.data(), row(a), dim_));
        nodes_[static_cast<size_t>(me)].radius = radius;
        if (to - from <= LEAF || radius <= 0) return me;
        // Two far-apart rows pull the rest to their side; split at the median so both halves are equal.
        std::vector<float> p(row(a), row(a) + dim_);
        size_t bi = farthest(p.data(), from, to);
        std::vector<float> r(row(bi), row(bi) + dim_);
        auto lean = [&](uint32_t i) {
            return squaredDistance(p.data(), &data_[i * dim_], dim_) -
                   squaredDistance(r.data(), &data_[i * dim_], dim_);
        };
        size_t mid = (from + to) / 2;
        auto at = [this](size_t i) {
            return order_.begin() + static_cast<long>(i);
        };
        std::nth_element(at(from), at(mid), at(to), [&](uint32_t x, uint32_t y) { return lean(x) < lean(y); });
        int l = split(from, mid), rr = split(mid, to);
        nodes_[static_cast<size_t>(me)].left = l;
        nodes_[static_cast<size_t>(me)].right = rr;
        return me;
    }
    void visit(int id, float toCentre, const float* q, TopK& best, size_t& examined) const {
        const Node& n = nodes_[static_cast<size_t>(id)];
        float nearest = std::max(0.0f, toCentre - n.radius - 1e-5f);  // small margin for rounding
        if (best.full() && nearest * nearest > best.worst()) return;
        if (n.left < 0) {
            for (size_t i = n.from; i < n.to; ++i, ++examined)
                best.offer(order_[i], squaredDistance(q, row(i), dim_));
            return;
        }
        float l = distance(q, n.left), r = distance(q, n.right);
        visit(l < r ? n.left : n.right, std::min(l, r), q, best, examined);
        visit(l < r ? n.right : n.left, std::max(l, r), q, best, examined);
    }
    size_t dim_ = 0;
    std::vector<float> data_, centres_;
    std::vector<uint32_t> order_;
    std::vector<Node> nodes_;
};
}  // namespace sw

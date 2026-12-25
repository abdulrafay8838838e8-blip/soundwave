#pragma once
// KD-tree index. Own code.
//
// Each node splits its rows in half on the dimension that varies most. A query goes to its own
// side first, and visits the other side only if the splitting line is nearer than the worst of the
// k best found so far. That never misses a true neighbour, so recall is 100%; the gain is in
// skipped rows. With 24 dimensions fewer branches can be skipped than in 2 or 3.
#include <algorithm>
#include <cmath>
#include <vector>
#include "search/Neighbour.h"
#include "structures/TopK.h"
namespace sw {
class KDANN {
public:
    void build(const float* rows, size_t n, size_t dim) {
        dim_ = dim;
        data_.assign(rows, rows + n * dim);
        order_.resize(n);
        for (size_t i = 0; i < n; ++i)
            order_[i] = static_cast<uint32_t>(i);
        nodes_.clear();
        if (n) split(0, n);
    }
    std::vector<Neighbour> query(const float* q, size_t k, size_t& examined) const {
        examined = 0;
        TopK best(k);
        if (!nodes_.empty() && k) visit(0, q, best, examined);
        return best.sorted();
    }

private:
    static constexpr size_t LEAF = 8;
    struct Node {
        size_t from, to;
        int axis = -1, left = -1, right = -1;
        float at = 0;
    };
    int split(size_t from, size_t to) {
        int me = static_cast<int>(nodes_.size());
        nodes_.push_back(Node{from, to});
        if (to - from <= LEAF) return me;
        size_t axis = 0;
        float widest = -1;
        for (size_t d = 0; d < dim_; ++d) {
            float lo = 1e30f, hi = -1e30f;
            for (size_t i = from; i < to; ++i) {
                float x = data_[order_[i] * dim_ + d];
                lo = std::min(lo, x);
                hi = std::max(hi, x);
            }
            if (hi - lo > widest) {
                widest = hi - lo;
                axis = d;
            }
        }
        if (widest <= 0) return me;  // identical rows: nothing to split
        size_t mid = (from + to) / 2;
        auto at = [this](size_t i) {
            return order_.begin() + static_cast<long>(i);
        };
        std::nth_element(at(from), at(mid), at(to),
                         [&](uint32_t a, uint32_t b) { return data_[a * dim_ + axis] < data_[b * dim_ + axis]; });
        float line = data_[order_[mid] * dim_ + axis];
        int l = split(from, mid), r = split(mid, to);
        Node& n = nodes_[static_cast<size_t>(me)];
        n.axis = static_cast<int>(axis);
        n.at = line;
        n.left = l;
        n.right = r;
        return me;
    }
    void visit(int id, const float* q, TopK& best, size_t& examined) const {
        const Node& n = nodes_[static_cast<size_t>(id)];
        if (n.axis < 0) {
            for (size_t i = n.from; i < n.to; ++i, ++examined)
                best.offer(order_[i], squaredDistance(q, &data_[order_[i] * dim_], dim_));
            return;
        }
        float gap = q[n.axis] - n.at;
        visit(gap < 0 ? n.left : n.right, q, best, examined);
        if (!best.full() || gap * gap <= best.worst()) visit(gap < 0 ? n.right : n.left, q, best, examined);
    }
    size_t dim_ = 0;
    std::vector<float> data_;
    std::vector<uint32_t> order_;
    std::vector<Node> nodes_;
};
}  // namespace sw

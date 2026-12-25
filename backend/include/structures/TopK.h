#pragma once
// The k nearest rows found so far: a heap with the farthest of them on top, ready to be replaced.
#include <cmath>
#include <cstdint>
#include <vector>
#include "search/Neighbour.h"
#include "structures/Heap.h"
namespace sw {
inline float squaredDistance(const float* a, const float* b, size_t n) {
    float s = 0;
    for (size_t i = 0; i < n; ++i) {
        float d = a[i] - b[i];
        s += d * d;
    }
    return s;
}
class TopK {
public:
    explicit TopK(size_t k) : k_(k) {}
    bool full() const { return heap_.size() >= k_; }
    float worst() const { return heap_.top().distance; }  // squared
    bool offer(uint32_t row, float squared) {
        if (full() && squared >= worst()) return false;
        if (full()) heap_.pop();
        heap_.push({row, squared});
        return true;
    }
    std::vector<Neighbour> sorted() {  // nearest first, with real distances
        std::vector<Neighbour> out(heap_.size());
        for (size_t i = out.size(); i-- > 0;) {
            out[i] = heap_.pop();
            out[i].distance = std::sqrt(out[i].distance);
        }
        return out;
    }

private:
    struct Farther {
        bool operator()(const Neighbour& a, const Neighbour& b) const {
            return a.distance > b.distance || (a.distance == b.distance && a.index > b.index);
        }
    };
    size_t k_;
    Heap<Neighbour, Farther> heap_;
};
}  // namespace sw

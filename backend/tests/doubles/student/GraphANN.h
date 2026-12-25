// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <algorithm>
#include <cmath>
#include "search/Neighbour.h"
namespace sw {
class GraphANN {
    std::vector<float> d;
    size_t n = 0, k = 0;

public:
    void build(const float* p, size_t rows, size_t dim) {
        d.assign(p, p + rows * dim);
        n = rows;
        k = dim;
    }
    std::vector<Neighbour> query(const float* q, size_t want, size_t& examined) const {
        std::vector<Neighbour> r;
        for (size_t i = 0; i < n; ++i) {
            float s = 0;
            for (size_t j = 0; j < k; ++j) {
                float x = q[j] - d[i * k + j];
                s += x * x;
            }
            r.push_back({static_cast<uint32_t>(i), std::sqrt(s)});
        }
        examined = n;
        std::sort(r.begin(), r.end(), [](auto& a, auto& b) { return a.distance < b.distance; });
        if (r.size() > want) r.resize(want);
        return r;
    }
};
}  // namespace sw

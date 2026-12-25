#pragma once
#include <cmath>
#include "storage/VectorItem.h"
namespace sw {
// Stored values are 0..1 with 0.5 = "don't know". Centring to -1..1 makes "don't know"
// contribute nothing to the dot product, so a query is only judged on what it mentions.
inline Vec centred(const Vec& v) {
    Vec o;
    for (size_t i = 0; i < DIM; ++i)
        o[i] = 2 * v[i] - 1;
    return o;
}
inline float norm(const Vec& v) {
    float s = 0;
    for (float f : v)
        s += f * f;
    return std::sqrt(s);
}
inline Vec unit(const Vec& v) {
    Vec o = centred(v);
    float n = norm(o);
    if (n > 1e-6f)
        for (float& f : o)
            f /= n;
    return o;
}
inline float cosine(const Vec& a, const Vec& b) {
    Vec x = unit(a), y = unit(b);
    float s = 0;
    for (size_t i = 0; i < DIM; ++i)
        s += x[i] * y[i];
    return s;
}
inline float euclidean(const Vec& a, const Vec& b) {
    float s = 0;
    for (size_t i = 0; i < DIM; ++i) {
        float d = a[i] - b[i];
        s += d * d;
    }
    return std::sqrt(s);
}
}  // namespace sw

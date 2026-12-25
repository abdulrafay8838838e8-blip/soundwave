#pragma once
// 14. Bloom filter. Own code.
//
// For n items and a wanted false-positive rate p:
//   bits   m = -n ln(p) / (ln 2)^2        hashes k = (m / n) ln 2
// "No" is always right. "Maybe" can be wrong, so the caller confirms it in the hash table.
// k different hashes are made from two: h1 + i * h2.
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>
namespace sw {
class BloomFilter {
public:
    BloomFilter(size_t expected, double falsePositives) {
        double n = static_cast<double>(std::max<size_t>(1, expected)), ln2 = std::log(2.0);
        m_ = static_cast<size_t>(std::ceil(-n * std::log(falsePositives) / (ln2 * ln2)));
        k_ = std::max(1, static_cast<int>(std::lround(static_cast<double>(m_) / n * ln2)));
        bits_.assign(m_ / 64 + 1, 0);
    }
    void add(const std::string& s) {
        auto [h1, h2] = hashes(s);
        for (int i = 0; i < k_; ++i) {
            size_t b = place(h1, h2, i);
            bits_[b / 64] |= uint64_t(1) << (b % 64);
        }
    }
    bool mightContain(const std::string& s) const {
        auto [h1, h2] = hashes(s);
        for (int i = 0; i < k_; ++i) {
            size_t b = place(h1, h2, i);
            if (!(bits_[b / 64] >> (b % 64) & 1)) return false;
        }
        return true;
    }
    size_t bitCount() const { return m_; }
    int hashCount() const { return k_; }

private:
    static std::pair<uint64_t, uint64_t> hashes(const std::string& s) {
        uint64_t a = 1469598103934665603ull;  // FNV-1a
        for (unsigned char c : s)
            a = (a ^ c) * 1099511628211ull;
        uint64_t b = a;  // a second, unrelated value from the same bytes (splitmix64)
        b = (b ^ (b >> 30)) * 0xbf58476d1ce4e5b9ull;
        b = (b ^ (b >> 27)) * 0x94d049bb133111ebull;
        return {a, (b ^ (b >> 31)) | 1};
    }
    size_t place(uint64_t h1, uint64_t h2, int i) const {
        return static_cast<size_t>((h1 + static_cast<uint64_t>(i) * h2) % m_);
    }
    size_t m_ = 0;
    int k_ = 0;
    std::vector<uint64_t> bits_;
};
}  // namespace sw

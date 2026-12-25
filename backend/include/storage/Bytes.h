#pragma once
// Explicit little-endian field serialization. Nothing in SOUNDWAVE ever dumps a
// C++ struct to disk: every field is written byte by byte, so files do not
// depend on compiler padding, alignment or the CPU's byte order.
#include <array>
#include <cstdint>
#include <cstring>
#include <stdexcept>
#include <string>
#include <vector>

namespace sw {

using Blob = std::vector<uint8_t>;

struct CorruptData : std::runtime_error {
    using std::runtime_error::runtime_error;
};

class ByteWriter {
public:
    Blob out;
    void u8(uint8_t v) { out.push_back(v); }
    void u16(uint16_t v) { le(v, 2); }
    void u32(uint32_t v) { le(v, 4); }
    void u64(uint64_t v) { le(v, 8); }
    void i32(int32_t v) { u32(static_cast<uint32_t>(v)); }
    void f32(float v) {
        uint32_t b;
        std::memcpy(&b, &v, 4);
        u32(b);
    }
    void raw(const uint8_t* p, size_t n) { out.insert(out.end(), p, p + n); }
    template <size_t N>
    void bytes(const std::array<uint8_t, N>& a) {
        raw(a.data(), N);
    }
    // Fixed-width UTF-8 text, zero padded. Cuts on a character boundary, never mid-character.
    void text(const std::string& s, size_t width) {
        size_t n = s.size() < width ? s.size() : width;
        while (n > 0 && n < s.size() && (static_cast<uint8_t>(s[n]) & 0xC0) == 0x80)
            --n;
        out.insert(out.end(), s.begin(), s.begin() + static_cast<long>(n));
        out.insert(out.end(), width - n, 0);
    }
    // Length-prefixed text, for journal entries and other variable-length data.
    void str(const std::string& s) {
        u32(static_cast<uint32_t>(s.size()));
        out.insert(out.end(), s.begin(), s.end());
    }

private:
    void le(uint64_t v, int n) {
        for (int i = 0; i < n; ++i)
            out.push_back(static_cast<uint8_t>(v >> (8 * i)));
    }
};

// Every read is bounds-checked; a short or damaged buffer throws CorruptData.
class ByteReader {
public:
    ByteReader(const uint8_t* p, size_t n) : p_(p), n_(n) {}
    explicit ByteReader(const Blob& b) : p_(b.data()), n_(b.size()) {}
    uint8_t u8() { return static_cast<uint8_t>(le(1)); }
    uint16_t u16() { return static_cast<uint16_t>(le(2)); }
    uint32_t u32() { return static_cast<uint32_t>(le(4)); }
    uint64_t u64() { return le(8); }
    int32_t i32() { return static_cast<int32_t>(u32()); }
    float f32() {
        uint32_t b = u32();
        float v;
        std::memcpy(&v, &b, 4);
        return v;
    }
    template <size_t N>
    std::array<uint8_t, N> bytes() {
        need(N);
        std::array<uint8_t, N> a;
        std::memcpy(a.data(), p_ + at_, N);
        at_ += N;
        return a;
    }
    Blob raw(size_t n) {
        need(n);
        Blob b(p_ + at_, p_ + at_ + n);
        at_ += n;
        return b;
    }
    std::string text(size_t width) {
        need(width);
        const char* s = reinterpret_cast<const char*>(p_ + at_);
        size_t n = 0;
        while (n < width && s[n])
            ++n;
        at_ += width;
        return std::string(s, n);
    }
    std::string str() {
        uint32_t n = u32();
        need(n);
        std::string s(reinterpret_cast<const char*>(p_ + at_), n);
        at_ += n;
        return s;
    }
    size_t remaining() const { return n_ - at_; }

private:
    void need(size_t n) const {
        if (n > n_ - at_) throw CorruptData("unexpected end of data");
    }
    uint64_t le(int n) {
        need(static_cast<size_t>(n));
        uint64_t v = 0;
        for (int i = 0; i < n; ++i)
            v |= uint64_t(p_[at_ + static_cast<size_t>(i)]) << (8 * i);
        at_ += static_cast<size_t>(n);
        return v;
    }
    const uint8_t* p_;
    size_t n_;
    size_t at_ = 0;
};

// CRC-32 (IEEE 802.3): detects damaged records and torn writes.
inline uint32_t crc32(const uint8_t* p, size_t n, uint32_t seed = 0) {
    static const auto table = [] {
        std::array<uint32_t, 256> t{};
        for (uint32_t i = 0; i < 256; ++i) {
            uint32_t c = i;
            for (int k = 0; k < 8; ++k)
                c = (c & 1) ? 0xEDB88320u ^ (c >> 1) : c >> 1;
            t[i] = c;
        }
        return t;
    }();
    uint32_t c = ~seed;
    for (size_t i = 0; i < n; ++i)
        c = table[(c ^ p[i]) & 0xFF] ^ (c >> 8);
    return ~c;
}
inline uint32_t crc32(const Blob& b) {
    return crc32(b.data(), b.size());
}

inline uint64_t fnv64(const std::string& s) {
    uint64_t h = 1469598103934665603ull;
    for (unsigned char c : s) {
        h ^= c;
        h *= 1099511628211ull;
    }
    return h;
}

}  // namespace sw

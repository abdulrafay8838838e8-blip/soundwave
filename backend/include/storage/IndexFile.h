#pragma once
// Sorted on-disk index: (key u64, value u32) pairs, 12 bytes each, ordered by key.
// lookup() binary-searches the FILE with seeks, so a record in a large table can be
// found in O(log n) small reads without loading or scanning the table.
#include "storage/FileUtil.h"

namespace sw {

struct IndexEntry {
    uint64_t key;
    uint32_t value;
};

// `entries` must already be sorted by key.
inline void writeIndex(const fs::path& p, const std::string& kind, const std::vector<IndexEntry>& entries) {
    ByteWriter w;
    for (auto& e : entries) {
        w.u64(e.key);
        w.u32(e.value);
    }
    writeWhole(p, kind, entries.size(), w.out);
}

inline bool lookupIndex(const fs::path& p, const std::string& kind, uint64_t key, uint32_t& value,
                        int* reads = nullptr) {
    std::ifstream f(p, std::ios::binary);
    Blob h(FileHeader::SIZE);
    f.read(reinterpret_cast<char*>(h.data()), FileHeader::SIZE);
    FileHeader head = FileHeader::decode(h, kind);
    uint64_t lo = 0, hi = head.count;
    while (lo < hi) {
        uint64_t mid = (lo + hi) / 2;
        uint8_t e[12];
        f.seekg(static_cast<long>(FileHeader::SIZE + mid * 12));
        f.read(reinterpret_cast<char*>(e), 12);
        if (!f) throw CorruptData("index file is truncated");
        if (reads) ++*reads;
        ByteReader r(e, 12);
        uint64_t k = r.u64();
        uint32_t v = r.u32();
        if (k == key) {
            value = v;
            return true;
        }
        if (k < key)
            lo = mid + 1;
        else
            hi = mid;
    }
    return false;
}

}  // namespace sw

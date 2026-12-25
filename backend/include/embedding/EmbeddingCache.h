#pragma once
// Remembers query text -> vector so a repeated search skips the neural network.
// Persisted in embedding_cache.bin; entries from another model version are dropped.
#include <atomic>
#include <mutex>
#include "structures/Structures.h"
#include "storage/FileUtil.h"
#include "storage/VectorItem.h"

namespace sw {
class EmbeddingCache {
public:
    static constexpr size_t MAX = 5000;
    void load(const fs::path& p, uint32_t modelId) {
        std::lock_guard<std::mutex> l(m_);
        path_ = p;
        model_ = modelId;
        map_ = HashTable<std::string, Vec>();
        if (!fs::exists(p)) return;
        Blob b = readWhole(p, "ECCH");
        ByteReader r(b);
        if (r.u32() != modelId) {
            ++invalidated_;
            return;
        }
        uint32_t n = r.u32();
        for (uint32_t i = 0; i < n; ++i) {
            std::string k = r.str();
            Vec v;
            for (float& f : v)
                f = r.f32();
            map_.insert(k, v);
        }
    }
    bool get(const std::string& key, Vec& out) {
        std::lock_guard<std::mutex> l(m_);
        if (const Vec* v = map_.find(key)) {
            out = *v;
            ++hits_;
            return true;
        }
        ++misses_;
        return false;
    }
    void put(const std::string& key, const Vec& v) {
        std::lock_guard<std::mutex> l(m_);
        if (map_.size() >= MAX) {
            map_ = HashTable<std::string, Vec>();
            ++invalidated_;
        }  // simple full reset when full
        map_.insert(key, v);
        dirty_ = true;
    }
    void clear() {
        std::lock_guard<std::mutex> l(m_);
        map_ = HashTable<std::string, Vec>();
        dirty_ = true;
        ++invalidated_;
    }
    void save() {
        std::lock_guard<std::mutex> l(m_);
        if (!dirty_ || path_.empty()) return;
        ByteWriter w;
        w.u32(model_);
        w.u32(static_cast<uint32_t>(map_.size()));
        map_.forEach([&](const std::string& k, const Vec& v) {
            w.str(k);
            for (float f : v)
                w.f32(f);
        });
        writeWhole(path_, "ECCH", map_.size(), w.out);
        dirty_ = false;
    }
    struct Stats {
        size_t entries;
        uint64_t hits, misses, invalidations;
    };
    Stats stats() const {
        std::lock_guard<std::mutex> l(m_);
        return {map_.size(), hits_, misses_, invalidated_};
    }

private:
    mutable std::mutex m_;
    HashTable<std::string, Vec> map_;
    fs::path path_;
    uint32_t model_ = 0;
    uint64_t hits_ = 0, misses_ = 0, invalidated_ = 0;
    bool dirty_ = false;
};
}  // namespace sw

#pragma once
// 10. Hash table. Built-in: std::unordered_map. It handles collisions by chaining (each bucket
// holds a short list) and rehashes into more buckets when the load factor passes 1.
#include <unordered_map>
namespace sw {
template <class K, class V>
class HashTable {
public:
    bool insert(const K& k, const V& v) { return m_.insert_or_assign(k, v).second; }
    V* find(const K& k) {
        auto i = m_.find(k);
        return i == m_.end() ? nullptr : &i->second;
    }
    const V* find(const K& k) const {
        auto i = m_.find(k);
        return i == m_.end() ? nullptr : &i->second;
    }
    bool erase(const K& k) { return m_.erase(k) > 0; }
    size_t size() const { return m_.size(); }
    size_t buckets() const { return m_.bucket_count(); }
    double loadFactor() const { return m_.load_factor(); }
    size_t collisions() const {  // items that share a bucket with an earlier one
        size_t n = 0;
        for (size_t b = 0; b < m_.bucket_count(); ++b)
            if (m_.bucket_size(b) > 1) n += m_.bucket_size(b) - 1;
        return n;
    }
    template <class F>
    void forEach(F visit) const {
        for (auto& e : m_)
            visit(e.first, e.second);
    }

private:
    std::unordered_map<K, V> m_;
};
}  // namespace sw

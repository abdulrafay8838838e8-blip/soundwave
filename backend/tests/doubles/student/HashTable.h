// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <unordered_map>
namespace sw {
template <class K, class V>
class HashTable {
    std::unordered_map<K, V> m;

public:
    bool insert(const K& k, const V& v) { return m.insert_or_assign(k, v).second; }
    V* find(const K& k) {
        auto i = m.find(k);
        return i == m.end() ? nullptr : &i->second;
    }
    const V* find(const K& k) const {
        auto i = m.find(k);
        return i == m.end() ? nullptr : &i->second;
    }
    bool erase(const K& k) { return m.erase(k) > 0; }
    size_t size() const { return m.size(); }
    size_t buckets() const { return m.bucket_count(); }
    size_t collisions() const { return 0; }
    double loadFactor() const { return m.load_factor(); }
    template <class F>
    void forEach(F f) const {
        for (auto& e : m)
            f(e.first, e.second);
    }
};
}  // namespace sw

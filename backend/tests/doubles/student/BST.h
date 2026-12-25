// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <map>
namespace sw {
template <class K, class V>
class BST {
    std::map<K, V> m;

public:
    bool insert(const K& k, const V& v) { return m.insert_or_assign(k, v).second; }
    const V* find(const K& k) const {
        auto i = m.find(k);
        return i == m.end() ? nullptr : &i->second;
    }
    bool erase(const K& k) { return m.erase(k) > 0; }
    size_t size() const { return m.size(); }
    int height() const { return -1; }
    template <class F>
    void range(const K& lo, const K& hi, F f) const {
        for (auto i = m.lower_bound(lo); i != m.end() && !(hi < i->first); ++i)
            if (!f(i->first, i->second)) return;
    }
};
}  // namespace sw

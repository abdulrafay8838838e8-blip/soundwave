#pragma once
// 8. Binary search tree. Built-in: std::map, a red-black tree (a BST that keeps itself balanced).
// range() starts at the first key >= lo in O(log n), then follows the sorted order.
#include <map>
namespace sw {
template <class K, class V>
class BST {
public:
    bool insert(const K& k, const V& v) { return m_.insert_or_assign(k, v).second; }
    const V* find(const K& k) const {
        auto i = m_.find(k);
        return i == m_.end() ? nullptr : &i->second;
    }
    bool erase(const K& k) { return m_.erase(k) > 0; }
    size_t size() const { return m_.size(); }
    template <class F>
    void range(const K& lo, const K& hi, F visit) const {
        for (auto i = m_.lower_bound(lo); i != m_.end() && !(hi < i->first); ++i)
            if (!visit(i->first, i->second)) return;
    }

private:
    std::map<K, V> m_;
};
}  // namespace sw

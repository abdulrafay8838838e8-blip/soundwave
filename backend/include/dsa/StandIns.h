#pragma once
// PLACEHOLDERS, NOT DATA STRUCTURES. Everything here is an O(n) scan over a plain
// std::vector so the server can boot before the team's versions exist. Each block
// disappears as soon as the matching backend/include/student/*.h file is added.
#include <algorithm>
#include <functional>
#include <utility>

namespace sw {

#ifndef SW_HAS_DYNARRAY
template <class T>
using DynArray = std::vector<T>;
#endif

#ifndef SW_HAS_CIRCULARQUEUE
template <class T>
class CircularQueue {  // shifts every element on each dequeue
public:
    explicit CircularQueue(size_t capacity) : cap_(capacity) {}
    bool enqueue(T v) {
        if (full()) return false;
        v_.push_back(std::move(v));
        return true;
    }
    bool dequeue(T& out) {
        if (v_.empty()) return false;
        out = std::move(v_.front());
        v_.erase(v_.begin());
        return true;
    }
    size_t size() const { return v_.size(); }
    size_t capacity() const { return cap_; }
    bool empty() const { return v_.empty(); }
    bool full() const { return v_.size() >= cap_; }

private:
    size_t cap_;
    std::vector<T> v_;
};
#endif

#ifndef SW_HAS_SORT
template <class T, class Less>
void sortArray(std::vector<T>& a, Less less) {
    std::stable_sort(a.begin(), a.end(), less);
}
#endif

template <class K, class V>
class LinearPairs {  // shared by the two lookup placeholders
public:
    bool insert(const K& k, const V& v) {
        if (V* p = find(k)) {
            *p = v;
            return false;
        }
        v_.push_back({k, v});
        return true;
    }
    V* find(const K& k) {
        for (auto& e : v_)
            if (e.first == k) return &e.second;
        return nullptr;
    }
    const V* find(const K& k) const {
        for (auto& e : v_)
            if (e.first == k) return &e.second;
        return nullptr;
    }
    bool erase(const K& k) {
        for (size_t i = 0; i < v_.size(); ++i)
            if (v_[i].first == k) {
                v_[i] = std::move(v_.back());
                v_.pop_back();
                return true;
            }
        return false;
    }
    size_t size() const { return v_.size(); }
    void clear() { v_.clear(); }
    template <class F>
    void forEach(F f) const {
        for (auto& e : v_)
            f(e.first, e.second);
    }

protected:
    std::vector<std::pair<K, V>> v_;
};

#ifndef SW_HAS_HASHTABLE
template <class K, class V>
class HashTable : public LinearPairs<K, V> {
public:
    size_t buckets() const { return 1; }
    size_t collisions() const { return 0; }
    double loadFactor() const { return static_cast<double>(this->size()); }
};
#endif

#ifndef SW_HAS_AVLTREE
template <class K, class V>
class AVLTree : public LinearPairs<K, V> {
public:
    int height() const { return static_cast<int>(this->size()); }
    template <class F>
    void inorder(F f) const {
        auto s = this->v_;
        std::sort(s.begin(), s.end(), [](auto& a, auto& b) { return a.first < b.first; });
        for (auto& e : s)
            f(e.first, e.second);
    }
};
#endif

#ifndef SW_HAS_BLOOMFILTER
class BloomFilter {  // "maybe" to everything: correct, never useful
public:
    BloomFilter(size_t, double) {}
    void add(const std::string&) {}
    bool mightContain(const std::string&) const { return true; }
    size_t bitCount() const { return 0; }
    int hashCount() const { return 0; }
};
#endif

}  // namespace sw

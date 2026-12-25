#pragma once
// 6. Doubly linked list. Built-in: std::list. A Handle stays valid while other items move, so
// a hash table can remember where a song is and move it to the front in O(1).
#include <list>
#include <utility>
namespace sw {
template <class T>
class LinkedList {
public:
    using Handle = typename std::list<T>::iterator;
    Handle pushFront(const T& v) { return l_.insert(l_.begin(), v); }
    void moveToFront(Handle h) { l_.splice(l_.begin(), l_, h); }  // relinks two neighbours, copies nothing
    void erase(Handle h) { l_.erase(h); }
    T popBack() {
        T v = std::move(l_.back());
        l_.pop_back();
        return v;
    }
    template <class F>
    void forEach(F f) const {
        for (auto& v : l_)
            f(v);
    }
    size_t size() const { return l_.size(); }
    bool empty() const { return l_.empty(); }

private:
    std::list<T> l_;
};
}  // namespace sw

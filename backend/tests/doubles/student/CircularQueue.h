// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <deque>
namespace sw {
template <class T>
class CircularQueue {
    std::deque<T> q;
    size_t c;

public:
    explicit CircularQueue(size_t n) : c(n) {}
    bool enqueue(T v) {
        if (full()) return false;
        q.push_back(std::move(v));
        return true;
    }
    bool dequeue(T& o) {
        if (q.empty()) return false;
        o = std::move(q.front());
        q.pop_front();
        return true;
    }
    size_t size() const { return q.size(); }
    size_t capacity() const { return c; }
    bool empty() const { return q.empty(); }
    bool full() const { return q.size() >= c; }
};
}  // namespace sw

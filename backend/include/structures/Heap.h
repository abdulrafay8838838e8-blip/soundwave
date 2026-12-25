#pragma once
// 5. Heap. Built-in: std::priority_queue. `before(a, b)` is true when a should come out first,
// the opposite way round from std::priority_queue's comparison, so it is flipped here.
#include <cstddef>
#include <queue>
#include <vector>
namespace sw {
template <class T, class Before>
class Heap {
    struct After {
        Before before;
        bool operator()(const T& a, const T& b) const { return before(b, a); }
    };

public:
    explicit Heap(Before before = Before()) : q_(After{before}) {}
    void push(const T& v) { q_.push(v); }
    T pop() {
        T v = q_.top();
        q_.pop();
        return v;
    }
    const T& top() const { return q_.top(); }
    bool empty() const { return q_.empty(); }
    size_t size() const { return q_.size(); }

private:
    std::priority_queue<T, std::vector<T>, After> q_;
};
}  // namespace sw

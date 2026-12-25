// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <functional>
#include <queue>
namespace sw {
template <class T, class Before>
class Heap {
    std::function<bool(const T&, const T&)> after;
    std::priority_queue<T, std::vector<T>, std::function<bool(const T&, const T&)>> q;

public:
    explicit Heap(Before b = Before()) : after([b](const T& x, const T& y) { return b(y, x); }), q(after) {}
    void push(const T& v) { q.push(v); }
    T pop() {
        T v = q.top();
        q.pop();
        return v;
    }
    const T& top() const { return q.top(); }
    bool empty() const { return q.empty(); }
    size_t size() const { return q.size(); }
};
}  // namespace sw

// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <stack>
namespace sw {
template <class T>
class Stack {
    std::stack<T> s;

public:
    void push(const T& v) { s.push(v); }
    T pop() {
        T v = s.top();
        s.pop();
        return v;
    }
    const T& top() const { return s.top(); }
    bool empty() const { return s.empty(); }
    size_t size() const { return s.size(); }
};
}  // namespace sw

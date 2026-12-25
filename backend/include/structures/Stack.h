#pragma once
// 2. Stack. Built-in: std::stack. pop() also returns the value, which std::stack does not.
#include <stack>
#include <utility>
namespace sw {
template <class T>
class Stack {
public:
    void push(const T& v) { s_.push(v); }
    T pop() {
        T v = std::move(s_.top());
        s_.pop();
        return v;
    }
    const T& top() const { return s_.top(); }
    bool empty() const { return s_.empty(); }
    size_t size() const { return s_.size(); }

private:
    std::stack<T> s_;
};
}  // namespace sw

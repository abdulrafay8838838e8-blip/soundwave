// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <vector>
namespace sw {
template <class T>
class DynArray {   // exposes only what TASKS.md promises, so the app can't rely on anything else
    std::vector<T> v;

public:
    DynArray() = default;
    void push_back(const T& x) { v.push_back(x); }
    void push_back(T&& x) { v.push_back(std::move(x)); }
    void pop_back() { v.pop_back(); }
    T& operator[](size_t i) { return v[i]; }
    const T& operator[](size_t i) const { return v[i]; }
    T* begin() { return v.data(); }
    T* end() { return v.data() + v.size(); }
    const T* begin() const { return v.data(); }
    const T* end() const { return v.data() + v.size(); }
    size_t size() const { return v.size(); }
    bool empty() const { return v.empty(); }
    void reserve(size_t n) { v.reserve(n); }
    void clear() { v.clear(); }
};
}  // namespace sw

// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <list>
namespace sw {
template <class T>
class LinkedList {
public:
    struct Node {
        T value;
    };

private:
    std::list<Node> l;

public:
    Node* pushFront(const T& v) {
        l.push_front(Node{v});
        return &l.front();
    }
    void moveToFront(Node* n) {
        for (auto i = l.begin(); i != l.end(); ++i)
            if (&*i == n) {
                l.splice(l.begin(), l, i);
                return;
            }
    }
    void erase(Node* n) {
        for (auto i = l.begin(); i != l.end(); ++i)
            if (&*i == n) {
                l.erase(i);
                return;
            }
    }
    T popBack() {
        T v = l.back().value;
        l.pop_back();
        return v;
    }
    template <class F>
    void forEach(F f) const {
        for (auto& n : l)
            f(n.value);
    }
    size_t size() const { return l.size(); }
    bool empty() const { return l.empty(); }
};
}  // namespace sw

#pragma once
// 9. AVL tree. Own code: C++ has no AVL tree (std::map is a red-black tree).
//
// Every node's two subtrees differ in height by at most 1. After an insert or erase, each node
// on the way back up is checked, and one of four rotations repairs it:
//   left-left: rotate right        left-right: rotate the child left, then rotate right
//   right-right: rotate left       right-left: rotate the child right, then rotate left
// Nodes live in one array and refer to each other by index, so copying the tree is just
// copying the array, and there is nothing to leak.
#include <algorithm>
#include <cstdint>
#include <vector>
namespace sw {
template <class K, class V>
class AVLTree {
public:
    bool insert(const K& k, const V& v) {  // true if new; an existing key gets the new value
        size_t before = size_;
        root_ = insertAt(root_, k, v);
        return size_ > before;
    }
    const V* find(const K& k) const {
        int n = root_;
        while (n != NIL) {
            if (k < t_[u(n)].key)
                n = t_[u(n)].left;
            else if (t_[u(n)].key < k)
                n = t_[u(n)].right;
            else
                return &t_[u(n)].value;
        }
        return nullptr;
    }
    bool erase(const K& k) {
        size_t before = size_;
        root_ = eraseAt(root_, k);
        return size_ < before;
    }
    size_t size() const { return size_; }
    int height() const { return h(root_); }
    template <class F>
    void inorder(F visit) const {
        walk(root_, visit);
    }

private:
    static constexpr int NIL = -1;
    struct Node {
        K key;
        V value;
        int left, right, height;
    };
    static size_t u(int i) { return static_cast<size_t>(i); }
    int h(int n) const { return n == NIL ? 0 : t_[u(n)].height; }
    void update(int n) { t_[u(n)].height = 1 + std::max(h(t_[u(n)].left), h(t_[u(n)].right)); }

    int rotateRight(int y) {
        int x = t_[u(y)].left;
        t_[u(y)].left = t_[u(x)].right;
        t_[u(x)].right = y;
        update(y);
        update(x);
        return x;
    }
    int rotateLeft(int x) {
        int y = t_[u(x)].right;
        t_[u(x)].right = t_[u(y)].left;
        t_[u(y)].left = x;
        update(x);
        update(y);
        return y;
    }
    int rebalance(int n) {
        update(n);
        int l = t_[u(n)].left, r = t_[u(n)].right, balance = h(l) - h(r);
        if (balance > 1) {
            if (h(t_[u(l)].left) < h(t_[u(l)].right)) {  // left-right
                int turned = rotateLeft(l);
                t_[u(n)].left = turned;
            }
            return rotateRight(n);
        }
        if (balance < -1) {
            if (h(t_[u(r)].right) < h(t_[u(r)].left)) {  // right-left
                int turned = rotateRight(r);
                t_[u(n)].right = turned;
            }
            return rotateLeft(n);
        }
        return n;
    }

    int insertAt(int n, const K& k, const V& v) {
        if (n == NIL) {
            ++size_;
            Node fresh{k, v, NIL, NIL, 1};
            if (free_.empty()) {
                t_.push_back(fresh);
                return static_cast<int>(t_.size()) - 1;
            }
            int i = free_.back();
            free_.pop_back();
            t_[u(i)] = fresh;
            return i;
        }
        // The recursive call may move the array, so its result is stored before indexing again.
        if (k < t_[u(n)].key) {
            int c = insertAt(t_[u(n)].left, k, v);
            t_[u(n)].left = c;
        } else if (t_[u(n)].key < k) {
            int c = insertAt(t_[u(n)].right, k, v);
            t_[u(n)].right = c;
        } else {
            t_[u(n)].value = v;
            return n;
        }
        return rebalance(n);
    }
    int eraseAt(int n, const K& k) {
        if (n == NIL) return NIL;
        if (k < t_[u(n)].key)
            t_[u(n)].left = eraseAt(t_[u(n)].left, k);
        else if (t_[u(n)].key < k)
            t_[u(n)].right = eraseAt(t_[u(n)].right, k);
        else {
            int l = t_[u(n)].left, r = t_[u(n)].right;
            if (l == NIL || r == NIL) {  // no child or one child: that child takes this place
                free_.push_back(n);
                --size_;
                return l == NIL ? r : l;
            }
            int next = r;  // two children: take the next key in order, then remove that node instead
            while (t_[u(next)].left != NIL)
                next = t_[u(next)].left;
            K key = t_[u(next)].key;
            t_[u(n)].key = key;
            t_[u(n)].value = t_[u(next)].value;
            t_[u(n)].right = eraseAt(r, key);
        }
        return rebalance(n);
    }
    template <class F>
    void walk(int n, F& visit) const {
        if (n == NIL) return;
        walk(t_[u(n)].left, visit);
        visit(t_[u(n)].key, t_[u(n)].value);
        walk(t_[u(n)].right, visit);
    }

    std::vector<Node> t_;
    std::vector<int> free_;
    int root_ = NIL;
    size_t size_ = 0;
};
}  // namespace sw

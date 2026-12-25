#pragma once
// 15. Skip list. Own code.
//
// A sorted linked list with express lanes. Each new node is in lane 0 and climbs one lane higher
// with probability 1/2. A search runs along the top lane until the next step would go too far,
// drops one lane, and repeats: about log2(n) steps on average.
#include <cstddef>
#include <random>
#include <vector>
namespace sw {
template <class K, class V>
class SkipList {
public:
    SkipList() : head_(new Node{K(), V(), std::vector<Node*>(LANES, nullptr)}) {}
    SkipList(const SkipList&) = delete;
    SkipList& operator=(const SkipList&) = delete;
    ~SkipList() {
        for (Node* n = head_; n;) {
            Node* next = n->next[0];
            delete n;
            n = next;
        }
    }
    bool insert(const K& k, const V& v) {  // true if new; an existing key gets the new value
        std::vector<Node*> before(LANES, head_);
        Node* n = descend(k, &before);
        if (n && !(k < n->key)) {
            n->value = v;
            return false;
        }
        size_t height = 1;
        while (height < LANES && (rng_() & 1))
            ++height;
        if (height > lanes_) lanes_ = height;
        Node* fresh = new Node{k, v, std::vector<Node*>(height, nullptr)};
        for (size_t i = 0; i < height; ++i) {
            fresh->next[i] = before[i]->next[i];
            before[i]->next[i] = fresh;
        }
        ++size_;
        return true;
    }
    const V* find(const K& k) const {
        Node* n = descend(k, nullptr);
        return n && !(k < n->key) ? &n->value : nullptr;
    }
    bool erase(const K& k) {
        std::vector<Node*> before(LANES, head_);
        Node* n = descend(k, &before);
        if (!n || k < n->key) return false;
        for (size_t i = 0; i < n->next.size(); ++i)
            before[i]->next[i] = n->next[i];
        delete n;
        --size_;
        return true;
    }
    // Every item with lo <= key <= hi, in order. visit(key, value) returns false to stop.
    template <class F>
    void range(const K& lo, const K& hi, F visit) const {
        for (Node* n = descend(lo, nullptr); n && !(hi < n->key); n = n->next[0])
            if (!visit(n->key, n->value)) return;
    }
    size_t size() const { return size_; }

private:
    static constexpr size_t LANES = 24;
    struct Node {
        K key;
        V value;
        std::vector<Node*> next;
    };
    // First node with key >= k. `before` receives the last smaller node in each lane.
    Node* descend(const K& k, std::vector<Node*>* before) const {
        Node* n = head_;
        for (size_t i = lanes_; i-- > 0;) {
            while (n->next[i] && n->next[i]->key < k)
                n = n->next[i];
            if (before) (*before)[i] = n;
        }
        return n->next[0];
    }
    Node* head_;
    size_t lanes_ = 1, size_ = 0;
    std::minstd_rand rng_{2026};
};
}  // namespace sw

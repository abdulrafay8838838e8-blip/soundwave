#pragma once
// The diagram's "ID Index" box: vector id -> slot in the dynamic array, balanced by the
// students' AVL tree. Ids and slots differ because a deleted vector's slot is reused.
#include "structures/Structures.h"
namespace sw {
class TreeIndex {
public:
    void put(uint32_t id, uint32_t slot) { tree_.insert(id, slot); }
    bool find(uint32_t id, uint32_t& slot) const {
        const uint32_t* p = tree_.find(id);
        if (!p) return false;
        slot = *p;
        return true;
    }
    void remove(uint32_t id) { tree_.erase(id); }
    void clear() { tree_ = AVLTree<uint32_t, uint32_t>(); }
    size_t size() const { return tree_.size(); }
    int height() const { return tree_.height(); }
    template <class F>
    void inorder(F f) const {
        tree_.inorder(f);
    }

private:
    AVLTree<uint32_t, uint32_t> tree_;
};
}  // namespace sw

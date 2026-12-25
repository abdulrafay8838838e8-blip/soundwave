#pragma once
// 7. Tree with preorder and level-order traversal. Own code: C++ has no general tree.
#include <cstdint>
#include <queue>
#include <string>
#include <unordered_map>
#include <vector>
namespace sw {
class GenreTree {
public:
    // parent 0 means "this is the root". False if the parent is unknown or the id is taken.
    bool add(uint32_t parent, uint32_t id, const std::string& name) {
        if (nodes_.count(id) || (parent && !nodes_.count(parent))) return false;
        nodes_[id] = Node{name, {}};
        if (parent) nodes_[parent].children.push_back(id);
        return true;
    }
    // A genre first, then everything under it: the order of an indented menu.
    template <class F>
    void preorder(uint32_t from, F visit) const {
        walk(from, 0, visit);
    }
    // All of one level before the next.
    template <class F>
    void levelOrder(uint32_t from, F visit) const {
        std::queue<std::pair<uint32_t, int>> q;
        if (nodes_.count(from)) q.push({from, 0});
        while (!q.empty()) {
            auto [id, depth] = q.front();
            q.pop();
            const Node& n = nodes_.at(id);
            visit(id, n.name, depth);
            for (uint32_t c : n.children)
                q.push({c, depth + 1});
        }
    }
    size_t size() const { return nodes_.size(); }

private:
    struct Node {
        std::string name;
        std::vector<uint32_t> children;
    };
    template <class F>
    void walk(uint32_t id, int depth, F& visit) const {
        auto it = nodes_.find(id);
        if (it == nodes_.end()) return;
        visit(id, it->second.name, depth);
        for (uint32_t c : it->second.children)
            walk(c, depth + 1, visit);
    }
    std::unordered_map<uint32_t, Node> nodes_;
};
}  // namespace sw

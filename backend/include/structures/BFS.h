#pragma once
// 11. Breadth-first search. Own code, on the built-in std::queue and std::unordered_set.
// Reaches every node by a shortest path, because nearer nodes always leave the queue first.
#include <cstdint>
#include <queue>
#include <unordered_set>
namespace sw {
// neighbours(node) -> std::vector<uint32_t>.  visit(node, depth, parent) -> false to stop.
template <class Neighbours, class Visit>
void bfs(uint32_t start, int maxDepth, Neighbours neighbours, Visit visit) {
    struct Step {
        uint32_t node;
        int depth;
        uint32_t parent;
    };
    std::queue<Step> waiting;
    std::unordered_set<uint32_t> seen{start};
    waiting.push({start, 0, start});
    while (!waiting.empty()) {
        Step s = waiting.front();
        waiting.pop();
        if (!visit(s.node, s.depth, s.parent)) return;
        if (s.depth == maxDepth) continue;
        for (uint32_t next : neighbours(s.node))
            if (seen.insert(next).second) waiting.push({next, s.depth + 1, s.node});
    }
}
}  // namespace sw

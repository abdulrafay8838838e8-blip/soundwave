#pragma once
// 12. Depth-first search. Own code. An explicit stack instead of recursion, so a long trail
// can't overflow the call stack. Neighbours are pushed in reverse so the first is explored first.
#include <cstdint>
#include <unordered_set>
#include "structures/Stack.h"
namespace sw {
template <class Neighbours, class Visit>
void dfs(uint32_t start, int maxDepth, Neighbours neighbours, Visit visit) {
    struct Step {
        uint32_t node;
        int depth;
        uint32_t parent;
    };
    Stack<Step> path;
    std::unordered_set<uint32_t> seen;
    path.push({start, 0, start});
    while (!path.empty()) {
        Step s = path.pop();
        if (!seen.insert(s.node).second) continue;  // reached by another route already
        if (!visit(s.node, s.depth, s.parent)) return;
        if (s.depth == maxDepth) continue;
        auto next = neighbours(s.node);
        for (size_t i = next.size(); i-- > 0;)
            if (!seen.count(next[i])) path.push({next[i], s.depth + 1, s.node});
    }
}
}  // namespace sw

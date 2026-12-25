// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <queue>
#include <set>
#include <tuple>
namespace sw {
template <class N, class V>
void bfs(uint32_t s, int maxDepth, N neighbours, V visit) {
    std::queue<std::tuple<uint32_t, int, uint32_t>> q;
    std::set<uint32_t> seen{s};
    q.push({s, 0, s});
    while (!q.empty()) {
        auto [u, d, p] = q.front();
        q.pop();
        if (!visit(u, d, p)) return;
        if (d == maxDepth) continue;
        for (uint32_t v : neighbours(u))
            if (seen.insert(v).second) q.push({v, d + 1, u});
    }
}
}  // namespace sw

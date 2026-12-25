// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <set>
#include <stack>
#include <tuple>
namespace sw {
template <class N, class V>
void dfs(uint32_t s, int maxDepth, N neighbours, V visit) {
    std::stack<std::tuple<uint32_t, int, uint32_t>> st;
    std::set<uint32_t> seen;
    st.push({s, 0, s});
    while (!st.empty()) {
        auto [u, d, p] = st.top();
        st.pop();
        if (!seen.insert(u).second) continue;
        if (!visit(u, d, p)) return;
        if (d == maxDepth) continue;
        auto n = neighbours(u);
        for (size_t i = n.size(); i-- > 0;)
            if (!seen.count(n[i])) st.push({n[i], d + 1, u});
    }
}
}  // namespace sw

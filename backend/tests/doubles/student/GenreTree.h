// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <map>
#include <string>
#include <vector>
namespace sw {
class GenreTree {
    struct E {
        uint32_t parent;
        std::string name;
        std::vector<uint32_t> kids;
    };
    std::map<uint32_t, E> m;
    template <class F>
    void walk(uint32_t id, int d, F& f) const {
        auto i = m.find(id);
        if (i == m.end()) return;
        f(id, i->second.name, d);
        for (uint32_t k : i->second.kids)
            walk(k, d + 1, f);
    }

public:
    bool add(uint32_t p, uint32_t id, const std::string& n) {
        if (m.count(id) || (p && !m.count(p))) return false;
        m[id] = {p, n, {}};
        if (p) m[p].kids.push_back(id);
        return true;
    }
    template <class F>
    void preorder(uint32_t from, F f) const {
        walk(from, 0, f);
    }
    size_t size() const { return m.size(); }
};
}  // namespace sw

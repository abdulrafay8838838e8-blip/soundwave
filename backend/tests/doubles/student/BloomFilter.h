// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <set>
#include <string>
namespace sw {
class BloomFilter {
    std::set<std::string> s;

public:
    BloomFilter(size_t, double) {}
    void add(const std::string& k) { s.insert(k); }
    bool mightContain(const std::string& k) const { return s.count(k) > 0; }
    size_t bitCount() const { return 0; }
    int hashCount() const { return 0; }
};
}  // namespace sw

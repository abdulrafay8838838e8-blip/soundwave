// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <cstdint>
#include <vector>
namespace sw {
inline std::vector<uint8_t> huffmanEncode(const std::vector<uint8_t>& b) {
    return b;
}
inline std::vector<uint8_t> huffmanDecode(const std::vector<uint8_t>& b, size_t) {
    return b;
}
}  // namespace sw

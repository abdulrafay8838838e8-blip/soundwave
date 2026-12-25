// TEST DOUBLE, NOT AN IMPLEMENTATION. A thin fake over the standard library, used only with
// -DSW_TEST_DOUBLES=ON to check that the surrounding application code calls the interface
// correctly. The course forbids submitting these containers as your structures.
#pragma once
#include <algorithm>
#include <vector>
namespace sw {
template <class T, class L>
void sortArray(std::vector<T>& a, L less) {
    std::stable_sort(a.begin(), a.end(), less);
}
}  // namespace sw

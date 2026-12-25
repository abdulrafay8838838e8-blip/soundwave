#pragma once
// 4. Sorting. Built-in: std::stable_sort, which is a merge sort. Stable means songs with
// equal scores keep their order, so a list doesn't shuffle between refreshes.
#include <algorithm>
#include <vector>
namespace sw {
template <class T, class Less>
void sortArray(std::vector<T>& a, Less less) {
    std::stable_sort(a.begin(), a.end(), less);
}
}  // namespace sw

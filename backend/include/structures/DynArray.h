#pragma once
// 1. Dynamic array. Built-in: std::vector (one contiguous block that doubles when full).
#include <vector>
namespace sw {
template <class T>
using DynArray = std::vector<T>;
}

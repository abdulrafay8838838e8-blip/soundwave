#pragma once
#include <cstdint>
#include <cstddef>
#include <vector>
namespace sw {
// What KDANN, BallANN and GraphANN return: row index into the matrix passed to build().
struct Neighbour {
    uint32_t index;
    float distance;
};
}  // namespace sw

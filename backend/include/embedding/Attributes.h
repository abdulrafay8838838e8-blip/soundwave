#pragma once
// The 24 named dimensions shared by every song vector and every query vector.
#include <array>
#include "storage/VectorItem.h"
namespace sw {
inline constexpr std::array<const char*, DIM> ATTRIBUTES = {
    "happy",   "sad",       "calm",     "romantic",     "energetic",  "intense", "nostalgic",   "spiritual",
    "fast",    "danceable", "acoustic", "instrumental", "electronic", "bright",  "dark",        "dreamy",
    "workout", "night",     "rainy",    "focus",        "party",      "travel",  "south_asian", "retro"};
inline int attributeIndex(const std::string& n) {
    for (size_t i = 0; i < DIM; ++i)
        if (n == ATTRIBUTES[i]) return static_cast<int>(i);
    return -1;
}
}  // namespace sw

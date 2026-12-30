#pragma once

// The looks to choose between, on the number keys. Only drawing reads them: how the graph works is
// the same in both. Pure.

#include <array>

namespace gv::prototype {

/// Both are all right angles, in ink and paper, with one flat shade.
struct Style {
    const char* name{""};
    bool isPixelled{false}; //!< Drawn in big pixels, its shade a chequer of two of them.
};

inline constexpr std::array<Style, 2> kStyles{{
    {.name = "Pixels", .isPixelled = true},
    {.name = "Blocks"},
}};

inline constexpr int kUsualStyle = 0;

/// The size of a big pixel, in points.
inline constexpr float kSmallestPixel = 1.0f;
inline constexpr float kUsualPixel = 2.0f;
inline constexpr float kLargestPixel = 5.0f;

} // namespace gv::prototype

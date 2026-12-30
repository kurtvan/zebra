#pragma once

// The looks to choose between, on the number keys. Only drawing reads them: how the graph works is
// the same in all of them. Pure.

#include <array>

namespace gv::prototype {

struct Style {
    const char* name{""};
    float corner{0.0f};     //!< How round a node is seen from the front.
    float edge{0.0f};       //!< How round its rim is. At most `corner`.
    float swell{0.0f};      //!< How puffed up its flat front looks.
    bool isSquare{true};    //!< All at right angles, with one flat shade. Off: round, with three.
    bool isPixelled{false}; //!< Drawn in big pixels, its shade a chequer of two of them.
};

inline constexpr std::array<Style, 3> kStyles{{
    {.name = "Soft", .corner = 36.0f, .edge = 24.0f, .swell = 0.62f, .isSquare = false},
    {.name = "Blocks"},
    {.name = "Pixels", .isPixelled = true},
}};

inline constexpr int kUsualStyle = 2;

/// The size of a big pixel, in points.
inline constexpr float kSmallestPixel = 1.0f;
inline constexpr float kUsualPixel = 2.0f;
inline constexpr float kLargestPixel = 5.0f;

} // namespace gv::prototype

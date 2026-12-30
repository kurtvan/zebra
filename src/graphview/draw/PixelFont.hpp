#pragma once

// The pixel font text is written in: Dear ImGui's own 13-pixel one. Only its letters are borrowed,
// for Lettering to draw. No OpenGL.

#include <array>
#include <vector>

namespace gv::graphview {

/// Where a letter goes round the pen, in shares of the text's size, and where it is in the atlas.
struct Letter {
    float left{0.0f}, top{0.0f}, width{0.0f}, height{0.0f};
    float u0{0.0f}, v0{0.0f}, u1{0.0f}, v1{0.0f};
};

/// Writes as the trail's arrow, >.
inline constexpr char kArrow = '\x01';

struct PixelFont {
    std::array<Letter, 128> letters{};  //!< ASCII, and kArrow.
    int width{0}, height{0};            //!< The atlas's.
    std::vector<unsigned char> atlas{}; //!< Row by row from the top: 255 for a dot of a letter.
};

/// Works beside a Dear ImGui that's in use, and leaves it and its fonts as they were.
auto BorrowPixelFont() -> PixelFont;

} // namespace gv::graphview

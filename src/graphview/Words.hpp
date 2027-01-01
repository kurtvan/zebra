#pragma once

// Words in the graph's pixel font: how wide they are, and making them fit. Pure.

#include <string>
#include <string_view>
#include <vector>

namespace gv::graphview {

/// Every letter is this wide, in shares of its size.
inline constexpr float kLetterWidth = 0.6f;

inline auto WidthOf(std::string_view text, float size) -> float
{
    return static_cast<float>(text.size()) * size * kLetterWidth;
}

/// `text` with only letters the font has, one byte each: "45°" becomes "45 deg".
auto PlainLetters(std::string_view text) -> std::string;

/// `text`, or as much of it as fits in `width` with "..." after it.
auto CutToFit(std::string_view text, float size, float width) -> std::string;

/// `text` over lines that fit in `width`, broken between words where it can be. What doesn't fit in
/// `most` lines is cut short.
auto BreakIntoLines(std::string_view text, float size, float width, int most)
    -> std::vector<std::string>;

/// `number` with this many decimals.
auto NumberText(float number, int decimals) -> std::string;

} // namespace gv::graphview

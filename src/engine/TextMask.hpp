#pragma once

// A Text node's letters: each line drawn once at a size into a row of one coverage mask, and where
// those rows go on the frame for the node's size, place, line spacing and alignment. Moving any of
// these only moves the rows. Pure: no GL. TextPicture keeps a node's mask as a texture; the web
// player follows the same rules (docs/code-map.md).

#include "engine/TextFont.hpp"
#include "model/Graph.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace gv::engine {

/// The longest side a mask is drawn at: bigger letters are drawn at this size and scaled up.
constexpr int kMaxTextMaskSide = 4096;

/// One line of text in a mask: a row from its left edge, `width` x `height` pixels.
struct TextMaskLine {
    int maskTop{0};
    int width{0}; //!< 0: a line with no ink.
    int height{0};
    int left{0};         //!< Pixels from where the line starts to its ink's left edge.
    int top{0};          //!< Pixels from the baseline down to its ink's top: negative above it.
    float advance{0.0f}; //!< How long the line is, in ems.

    auto operator==(const TextMaskLine&) const -> bool = default;
};

/// Text drawn at `pixelsPerEm`: how much of each pixel its ink covers, one row per line.
struct TextMask {
    int width{0};
    int height{0};
    std::vector<std::uint8_t> coverage; //!< Top row first.
    std::vector<TextMaskLine> lines;    //!< Empty: nothing could be drawn.
    float pixelsPerEm{0.0f};
    float ascent{0.0f}; //!< The font's, in ems.
    float descent{0.0f};
};

/// `text` (UTF-8, "\n" between lines) drawn in `font` at `pixelsPerEm`, or smaller if it would be
/// over kMaxTextMaskSide.
auto DrawTextMask(const TextFont& font, const std::string& text, float pixelsPerEm) -> TextMask;

/// Where one line's row goes on the frame, in pixels from its bottom left, and the part of the mask
/// it is, 0..1 from the mask's top left.
struct TextQuad {
    float left{0.0f};
    float bottom{0.0f};
    float right{0.0f};
    float top{0.0f};
    float maskLeft{0.0f};
    float maskTop{0.0f};
    float maskRight{0.0f};
    float maskBottom{0.0f};

    auto operator==(const TextQuad&) const -> bool = default;
};

/// The lines of `mask` (drawn at any size) placed on a `width` x `height` frame as `look` says, as
/// CSS lays out a block of text with its font-size and line-height. `atRest` puts each line on
/// whole pixels, so a mask drawn at this size is copied pixel for pixel.
auto PlaceTextLines(const model::TextParams& look,
                    const TextMask& mask,
                    int width,
                    int height,
                    bool atRest) -> std::vector<TextQuad>;

} // namespace gv::engine

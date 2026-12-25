#pragma once

// The font files Text nodes draw with (stb_truetype): a font's measures and its letters' shapes.
// Pure: no GL. TextMask lays lines out and draws them with one.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <string>
#include <vector>

namespace gv::engine {

/// One glyph drawn small: how much of each pixel its ink covers, and where it goes.
struct GlyphBitmap {
    int left{0}; //!< Whole pixels from the pen, before its fraction of a pixel, to the bitmap.
    int top{0};  //!< Pixels from the baseline down to it: negative above the baseline.
    int width{0};
    int height{0};
    std::vector<std::uint8_t> coverage; //!< Top row first; empty for a glyph with no ink.
};

struct GlyphSize {
    float width{0.0f};
    float height{0.0f};
};

/// A .ttf or .otf file's outlines. Lengths are in ems: 1 is the letters' size. Safe to share
/// between threads once read.
class TextFont
{
public:
    /// `bytes` as a font; null if they aren't one, or only part of one.
    static auto Read(std::vector<unsigned char> bytes) -> std::shared_ptr<const TextFont>;
    ~TextFont();

    /// The height above the baseline, and the depth below it, that the font asks for.
    auto Ascent() const -> float;
    auto Descent() const -> float;
    /// The size of a box around any of its glyphs, all drawn from the same point.
    auto LargestGlyph() const -> GlyphSize;

    /// The glyph for a Unicode character: 0, the font's "missing" box, if it has none.
    auto GlyphOf(char32_t character) const -> int;
    auto Advance(int glyph) const -> float;
    auto Kerning(int left, int right) const -> float;

    /// `glyph` at `pixelsPerEm`, its pen `fraction` (0..1) of a pixel into the first one.
    auto DrawGlyph(int glyph, float pixelsPerEm, float fraction) const -> GlyphBitmap;

private:
    struct Data;
    explicit TextFont(std::unique_ptr<Data> data);
    std::unique_ptr<Data> m_data;
};

/// The font a Text node with font file `path` draws with: Fira Mono for an empty path, and while
/// its own can't be read (FontProblem says why). Null: Fira Mono is missing too. Read once, and
/// again after the file changes. Reads from disk, so never call it from the live frame.
auto FontToDrawWith(const std::filesystem::path& path) -> std::shared_ptr<const TextFont>;

/// Why the font file `path` couldn't be read when a Text last drew with it, or "". Reads nothing.
auto FontProblem(const std::filesystem::path& path) -> std::string;

} // namespace gv::engine

// Drawing lines of text into a coverage mask, and placing them on the frame.

#include "engine/TextMask.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>
#include <utility>

namespace gv::engine {

namespace {

/// Clear rows between two lines in the mask, so scaling it down doesn't mix them.
constexpr int kGapBetweenLines = 4;

/// Below this many pixels an em, text that still doesn't fit a mask isn't drawn at all.
constexpr float kSmallestPixelsPerEm = 2.0f;

constexpr char32_t kUnreadable = 0xFFFD; // the replacement character

/// How many bytes the UTF-8 character starting with `lead` has; 0 if none starts with it.
auto Utf8Length(unsigned char lead) -> size_t
{
    if (lead < 0x80)
        return 1;

    if (lead >= 0xC2 && lead < 0xE0)
        return 2;

    if (lead >= 0xE0 && lead < 0xF0)
        return 3;

    return lead >= 0xF0 && lead < 0xF5 ? 4 : 0;
}

/// Takes the first character off `text`. A byte that isn't UTF-8 gives kUnreadable.
auto TakeCharacter(std::string_view& text) -> char32_t
{
    const auto lead = static_cast<unsigned char>(text.front());
    const size_t length = Utf8Length(lead);
    const auto continues = [](char byte) {
        return (static_cast<unsigned char>(byte) & 0xC0) == 0x80;
    };
    const bool whole = length > 0 && length <= text.size() &&
                       std::ranges::all_of(text.substr(1, length - 1), continues);

    if (!whole)
    {
        text.remove_prefix(1);
        return kUnreadable;
    }

    char32_t character = length == 1 ? lead : lead & (0x7Fu >> length);

    for (const char byte : text.substr(1, length - 1))
        character = (character << 6) | (static_cast<unsigned char>(byte) & 0x3F);

    text.remove_prefix(length);
    return character;
}

/// `text`'s lines as characters. A tab is a space, as on a web page's canvas.
auto SplitLines(std::string_view text) -> std::vector<std::u32string>
{
    std::vector<std::u32string> lines(1);

    while (!text.empty())
    {
        const char32_t character = TakeCharacter(text);

        if (character == U'\n')
            lines.emplace_back();
        else if (character != U'\r')
            lines.back() += character == U'\t' ? U' ' : character;
    }

    return lines;
}

/// One line's glyphs, each with where its pen is, in ems from the line's start.
struct LaidOutLine {
    std::vector<std::pair<int, float>> glyphs;
    float advance{0.0f};
};

auto LayOutLine(const TextFont& font, const std::u32string& text) -> LaidOutLine
{
    LaidOutLine line;

    for (const char32_t character : text)
    {
        const int glyph = font.GlyphOf(character);

        if (!line.glyphs.empty())
            line.advance += font.Kerning(line.glyphs.back().first, glyph);

        line.glyphs.emplace_back(glyph, line.advance);
        line.advance += font.Advance(glyph);
    }

    return line;
}

/// `pixelsPerEm`, or the most that keeps a mask of `lines` within kMaxTextMaskSide. Worked out from
/// the font's measures, before any letter is drawn.
auto SizeThatFits(const TextFont& font, const std::vector<LaidOutLine>& lines, float pixelsPerEm)
    -> float
{
    constexpr float kRoundedUp = 2.0f; // a letter's box grows to whole pixels at both ends
    const auto most = static_cast<float>(kMaxTextMaskSide);
    const auto count = static_cast<float>(lines.size());
    const float longest = std::ranges::max(lines, {}, &LaidOutLine::advance).advance;

    const GlyphSize largest = font.LargestGlyph();
    const float widthInEms = longest + largest.width;
    const float heightInEms = count * largest.height;
    const float widthLeft = most - kRoundedUp;
    const float heightLeft = most - count * (kGapBetweenLines + kRoundedUp);

    return std::min({pixelsPerEm, widthLeft / widthInEms, heightLeft / heightInEms});
}

struct PlacedGlyph {
    int x{0}; //!< Pixels from the line's start to the glyph's bitmap.
    GlyphBitmap bitmap;
};

/// One line drawn, before it has a place in the mask.
struct DrawnLine {
    TextMaskLine line;
    std::vector<PlacedGlyph> glyphs;
};

/// Sets `drawn`'s ink box to the one around all its glyphs.
void MeasureInk(DrawnLine& drawn)
{
    if (drawn.glyphs.empty())
        return;

    const auto& first = drawn.glyphs.front();
    int left = first.x;
    int top = first.bitmap.top;
    int right = left;
    int bottom = top;

    for (const auto& [x, bitmap] : drawn.glyphs)
    {
        left = std::min(left, x);
        top = std::min(top, bitmap.top);
        right = std::max(right, x + bitmap.width);
        bottom = std::max(bottom, bitmap.top + bitmap.height);
    }

    drawn.line.left = left;
    drawn.line.top = top;
    drawn.line.width = right - left;
    drawn.line.height = bottom - top;
}

auto DrawLine(const TextFont& font, const LaidOutLine& text, float pixelsPerEm) -> DrawnLine
{
    DrawnLine drawn;

    for (const auto& [glyph, pen] : text.glyphs)
    {
        const float x = pen * pixelsPerEm;
        const float whole = std::floor(x);
        GlyphBitmap bitmap = font.DrawGlyph(glyph, pixelsPerEm, x - whole);

        if (!bitmap.coverage.empty())
            drawn.glyphs.push_back({static_cast<int>(whole) + bitmap.left, std::move(bitmap)});
    }

    drawn.line.advance = text.advance;
    MeasureInk(drawn);
    return drawn;
}

/// Gives each line its row, and `mask` the size that holds them all.
void StackLines(TextMask& mask, std::vector<DrawnLine>& drawn)
{
    for (DrawnLine& line : drawn)
    {
        line.line.maskTop = mask.height;
        mask.width = std::max(mask.width, line.line.width);

        if (line.line.width > 0)
            mask.height += line.line.height + kGapBetweenLines;

        mask.lines.push_back(line.line);
    }
}

/// Copies `glyph` into its line's row; where two overlap, the one with more ink shows.
void CopyGlyph(TextMask& mask, const TextMaskLine& line, const PlacedGlyph& glyph)
{
    const GlyphBitmap& bitmap = glyph.bitmap;
    const int left = glyph.x - line.left;
    const int top = line.maskTop + bitmap.top - line.top;

    for (int y = 0; y < bitmap.height; ++y)
    {
        const std::uint8_t* from =
            bitmap.coverage.data() + static_cast<size_t>(y) * static_cast<size_t>(bitmap.width);
        std::uint8_t* to = mask.coverage.data() +
                           static_cast<size_t>(top + y) * static_cast<size_t>(mask.width) + left;

        for (int x = 0; x < bitmap.width; ++x)
            to[x] = std::max(to[x], from[x]);
    }
}

/// The length of `mask`'s longest line, in ems: how wide the block of text is.
auto BlockWidth(const TextMask& mask) -> float
{
    float width = 0.0f;

    for (const TextMaskLine& line : mask.lines)
        width = std::max(width, line.advance);

    return width;
}

/// Where the whole block of text goes on the frame, in pixels from its bottom left.
struct TextBlock {
    float left{0.0f};
    float top{0.0f};
    float width{0.0f};
    float em{0.0f};
    float lineHeight{0.0f};
    float baseline{0.0f}; //!< From the top of a line's box down to its baseline.
};

/// The block as Place Image places a picture (between the margins, by its own size), its lines as
/// CSS does: a line's spare height is shared above and below its letters.
auto PlaceBlock(const model::TextParams& look, const TextMask& mask, int width, int height)
    -> TextBlock
{
    const auto frameWidth = static_cast<float>(width);
    const auto frameHeight = static_cast<float>(height);

    TextBlock block;
    block.em = look.size * frameWidth;
    block.width = BlockWidth(mask) * block.em;
    block.lineHeight = look.lineSpacing * block.em;
    const float blockHeight = block.lineHeight * static_cast<float>(mask.lines.size());

    const float gapX = look.marginX * frameWidth;
    const float gapY = look.marginY * frameWidth;
    block.left = std::lerp(gapX, frameWidth - block.width - gapX, look.anchorX);
    block.top = std::lerp(gapY, frameHeight - blockHeight - gapY, look.anchorY) + blockHeight;

    const float spare = block.lineHeight - (mask.ascent + mask.descent) * block.em;
    block.baseline = spare * 0.5f + mask.ascent * block.em;
    return block;
}

/// `line`'s row with its line starting at `startX` on the baseline at `baselineY`, scaled by
/// `scale`.
auto QuadOf(const TextMaskLine& line,
            const TextMask& mask,
            float startX,
            float baselineY,
            float scale) -> TextQuad
{
    const auto width = static_cast<float>(line.width);
    const auto height = static_cast<float>(line.height);
    const auto maskHeight = static_cast<float>(mask.height);

    TextQuad quad;
    quad.left = startX + static_cast<float>(line.left) * scale;
    quad.right = quad.left + width * scale;
    quad.top = baselineY - static_cast<float>(line.top) * scale;
    quad.bottom = quad.top - height * scale;
    quad.maskRight = width / static_cast<float>(mask.width);
    quad.maskTop = static_cast<float>(line.maskTop) / maskHeight;
    quad.maskBottom = static_cast<float>(line.maskTop + line.height) / maskHeight;
    return quad;
}

} // namespace

auto DrawTextMask(const TextFont& font, const std::string& text, float pixelsPerEm) -> TextMask
{
    std::vector<LaidOutLine> lines;

    for (const std::u32string& line : SplitLines(text))
        lines.push_back(LayOutLine(font, line));

    const float size = SizeThatFits(font, lines, pixelsPerEm);
    const bool tooLong = size < pixelsPerEm && size < kSmallestPixelsPerEm;

    if (tooLong)
        return {};

    std::vector<DrawnLine> drawn;

    for (const LaidOutLine& line : lines)
        drawn.push_back(DrawLine(font, line, size));

    TextMask mask{.pixelsPerEm = size, .ascent = font.Ascent(), .descent = font.Descent()};
    StackLines(mask, drawn);
    mask.coverage.resize(static_cast<size_t>(mask.width) * static_cast<size_t>(mask.height));

    for (size_t i = 0; i < drawn.size(); ++i)
    {
        for (const PlacedGlyph& glyph : drawn[i].glyphs)
            CopyGlyph(mask, mask.lines[i], glyph);
    }

    return mask;
}

auto PlaceTextLines(const model::TextParams& look,
                    const TextMask& mask,
                    int width,
                    int height,
                    bool atRest) -> std::vector<TextQuad>
{
    const TextBlock block = PlaceBlock(look, mask, width, height);

    if (block.em <= 0.0f || mask.pixelsPerEm <= 0.0f)
        return {};

    const float scale = block.em / mask.pixelsPerEm;
    const float alignment = static_cast<float>(look.align) * 0.5f; // 0, a half or 1
    std::vector<TextQuad> quads;

    for (size_t i = 0; i < mask.lines.size(); ++i)
    {
        const TextMaskLine& line = mask.lines[i];

        if (line.width == 0)
            continue;

        const float shorter = block.width - line.advance * block.em;
        const float startX = block.left + shorter * alignment;
        const float lineTop = block.top - block.lineHeight * static_cast<float>(i);
        const float baselineY = lineTop - block.baseline;

        quads.push_back(atRest
                            ? QuadOf(line, mask, std::round(startX), std::round(baselineY), scale)
                            : QuadOf(line, mask, startX, baselineY, scale));
    }

    return quads;
}

} // namespace gv::engine

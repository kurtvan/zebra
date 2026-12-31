// Takes the letters out of Dear ImGui. See PixelFont.hpp.

#include "graphview/draw/PixelFont.hpp"

#include "graphview/Trail.hpp"

#include <imgui.h>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstddef>
#include <cstdlib>

namespace gv::graphview {

namespace {

constexpr int kEdge = 2; // dots

/// A letter's place in the atlas, in whole dots.
struct Cell {
    int left{0}, top{0}, wide{0}, tall{0};
};

auto CellOf(const Letter& letter, const PixelFont& font) -> Cell
{
    const auto inDots = [](float share, int of) {
        return static_cast<int>(std::lround(share * static_cast<float>(of)));
    };
    const int left = inDots(letter.u0, font.width);
    const int top = inDots(letter.v0, font.height);
    return {left, top, inDots(letter.u1, font.width) - left, inDots(letter.v1, font.height) - top};
}

/// Whether a dot of the letter in `cell` is within an edge's width of this place in it.
auto IsByLetter(const PixelFont& font, const Cell& cell, int x, int y) -> bool
{
    constexpr int kRound = kEdge + 1; // no further than this slantwise
    for (int down = -kEdge; down <= kEdge; ++down)
    {
        for (int across = -kEdge; across <= kEdge; ++across)
        {
            const int column = x + across;
            const int row = y + down;
            const bool isInCell = column >= 0 && column < cell.wide && row >= 0 && row < cell.tall;
            const bool isNear = std::abs(across) + std::abs(down) <= kRound;
            const int place = (cell.top + row) * font.width + cell.left + column;
            if (isInCell && isNear && font.atlas[static_cast<std::size_t>(place)] > 127)
                return true;
        }
    }
    return false;
}

/// Draws the letter that's in `cell`, grown by its edge, with its top left at `to`.
void DrawEdge(PixelFont& font, const Cell& cell, const Cell& to)
{
    for (int y = 0; y < to.tall; ++y)
    {
        for (int x = 0; x < to.wide; ++x)
        {
            const int place = (to.top + y) * font.width + to.left + x;
            const bool isBy = IsByLetter(font, cell, x - kEdge, y - kEdge);
            font.atlas[static_cast<std::size_t>(place)] = isBy ? 255 : 0;
        }
    }
}

/// Its edge as a letter to write, from its place in the atlas. It goes round `letter`.
auto EdgeOf(const Letter& letter, const Cell& at, const PixelFont& font) -> Letter
{
    constexpr float kGrown = static_cast<float>(kEdge) * kDotOfLetter;
    const auto across = static_cast<float>(font.width);
    const auto down = static_cast<float>(font.height);
    return {.left = letter.left - kGrown,
            .top = letter.top + kGrown,
            .width = letter.width + 2.0f * kGrown,
            .height = letter.height + 2.0f * kGrown,
            .u0 = static_cast<float>(at.left) / across,
            .v0 = static_cast<float>(at.top) / down,
            .u1 = static_cast<float>(at.left + at.wide) / across,
            .v1 = static_cast<float>(at.top + at.tall) / down};
}

/// Fills in `edges`, in new rows under the letters in the atlas.
void AddEdges(PixelFont& font)
{
    constexpr int kWide = 7 + 2 * kEdge + 1; // with a free dot, so none blends into the next
    constexpr int kTall = 13 + 2 * kEdge + 1;
    const int perLine = font.width / kWide;
    const int lines = static_cast<int>(font.letters.size()) / perLine + 1;
    const int before = font.height;
    std::array<Cell, 128> cells{};
    std::ranges::transform(font.letters, cells.begin(),
                           [&](const Letter& letter) { return CellOf(letter, font); });

    font.height = before + 1 + lines * kTall;
    font.atlas.resize(static_cast<std::size_t>(font.width) * static_cast<std::size_t>(font.height));
    for (std::size_t i = 0; i < cells.size(); ++i)
    {
        Letter& letter = font.letters[i];
        const Cell& cell = cells[i];
        const auto place = static_cast<int>(i);
        const Cell to{place % perLine * kWide, before + 1 + place / perLine * kTall,
                      cell.wide + 2 * kEdge, cell.tall + 2 * kEdge};
        letter.v0 = static_cast<float>(cell.top) / static_cast<float>(font.height);
        letter.v1 = static_cast<float>(cell.top + cell.tall) / static_cast<float>(font.height);
        if (letter.width <= 0.0f)
            continue;

        DrawEdge(font, cell, to);
        font.edges[i] = EdgeOf(letter, to, font);
    }
}

/// From the fonts of the Dear ImGui that's current.
auto ReadPixelFont() -> PixelFont
{
    constexpr float kFontPixels = 13.0f;

    PixelFont font;
    ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
    ImFont* letters = fonts.AddFontDefaultBitmap();
    unsigned char* pixels = nullptr;
    fonts.GetTexDataAsAlpha8(&pixels, &font.width, &font.height);
    font.atlas.assign(pixels, pixels + static_cast<std::ptrdiff_t>(font.width) * font.height);

    ImFontBaked* baked = letters->GetFontBaked(kFontPixels);
    const auto keep = [&](char as, char letter) {
        const ImFontGlyph* glyph = baked->FindGlyph(static_cast<ImWchar>(letter));
        font.letters[static_cast<std::size_t>(as)] = {
            .left = glyph->X0 * kDotOfLetter,
            .top = (baked->Ascent - glyph->Y0) * kDotOfLetter,
            .width = (glyph->X1 - glyph->X0) * kDotOfLetter,
            .height = (glyph->Y1 - glyph->Y0) * kDotOfLetter,
            .u0 = glyph->U0,
            .v0 = glyph->V0,
            .u1 = glyph->U1,
            .v1 = glyph->V1};
    };
    keep(kArrow, '>');
    for (char letter = '!'; letter <= '~'; ++letter)
        keep(letter, letter);
    AddEdges(font);
    return font;
}

} // namespace

auto BorrowPixelFont() -> PixelFont
{
    // A new context doesn't become the current one if there is one already.
    ImGuiContext* inUse = ImGui::GetCurrentContext();
    ImGuiContext* ours = ImGui::CreateContext();
    ImGui::SetCurrentContext(ours);
    PixelFont font = ReadPixelFont();

    ImGui::DestroyContext(ours);
    ImGui::SetCurrentContext(inUse);
    return font;
}

} // namespace gv::graphview

// Takes the letters out of Dear ImGui. See PixelFont.hpp.

#include "graphview/draw/PixelFont.hpp"

#include "graphview/Trail.hpp"

#include <imgui.h>

#include <cstddef>

namespace gv::graphview {

namespace {

/// From the fonts of the Dear ImGui that's current.
auto ReadPixelFont() -> PixelFont
{
    constexpr float kFontPixels = 13.0f;
    constexpr float kAcross = 7.0f;
    constexpr float kDot = kLetterWidth / kAcross; // in shares of a letter's size

    PixelFont font;
    ImFontAtlas& fonts = *ImGui::GetIO().Fonts;
    ImFont* letters = fonts.AddFontDefaultBitmap();
    unsigned char* pixels = nullptr;
    fonts.GetTexDataAsAlpha8(&pixels, &font.width, &font.height);
    font.atlas.assign(pixels, pixels + static_cast<std::ptrdiff_t>(font.width) * font.height);

    ImFontBaked* baked = letters->GetFontBaked(kFontPixels);
    const auto keep = [&](char as, char letter) {
        const ImFontGlyph* glyph = baked->FindGlyph(static_cast<ImWchar>(letter));
        font.letters[static_cast<std::size_t>(as)] = {.left = glyph->X0 * kDot,
                                                      .top = (baked->Ascent - glyph->Y0) * kDot,
                                                      .width = (glyph->X1 - glyph->X0) * kDot,
                                                      .height = (glyph->Y1 - glyph->Y0) * kDot,
                                                      .u0 = glyph->U0,
                                                      .v0 = glyph->V0,
                                                      .u1 = glyph->U1,
                                                      .v1 = glyph->V1};
    };
    keep(kArrow, '>');
    for (char letter = '!'; letter <= '~'; ++letter)
        keep(letter, letter);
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

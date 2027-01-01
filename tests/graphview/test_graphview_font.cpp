// The 3D graph's pixel font (src/graphview/draw/PixelFont.hpp): that borrowing it from Dear ImGui
// leaves the app's own Dear ImGui alone, and that every letter has an edge to lay behind it.

#include "graphview/draw/PixelFont.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <imgui.h>

#include <algorithm>
#include <cmath>
#include <cstddef>

using namespace gv::graphview;

TEST_CASE("3D graph: borrowing the pixel font leaves a Dear ImGui in use as it was", "[graphview]")
{
    const PixelFont alone = BorrowPixelFont();
    CHECK(ImGui::GetCurrentContext() == nullptr);
    CHECK(alone.letters['A'].width > 0.0f);
    CHECK(std::ranges::count(alone.atlas, 255) > 0);

    ImGuiContext* apps = ImGui::CreateContext();
    const PixelFont beside = BorrowPixelFont();
    CHECK(ImGui::GetCurrentContext() == apps);
    CHECK(ImGui::GetIO().Fonts->Fonts.empty());
    CHECK(beside.atlas == alone.atlas);
    CHECK(beside.letters['A'].u0 == alone.letters['A'].u0);
    ImGui::DestroyContext(apps);
}

TEST_CASE("3D graph: a letter's edge is two dots bigger all round, and covers it", "[graphview]")
{
    const PixelFont font = BorrowPixelFont();
    const auto wide = static_cast<float>(font.width);
    const auto tall = static_cast<float>(font.height);
    const auto isInked = [&](const Letter& letter, int x, int y) {
        const auto left = static_cast<int>(std::lround(letter.u0 * wide));
        const auto top = static_cast<int>(std::lround(letter.v0 * tall));
        const int place = (top + y) * font.width + left + x;
        return font.atlas[static_cast<std::size_t>(place)] > 127;
    };

    for (char character = '!'; character <= '~'; ++character)
    {
        CAPTURE(character);
        const Letter& letter = font.letters[static_cast<std::size_t>(character)];
        const Letter& edge = font.edges[static_cast<std::size_t>(character)];
        CHECK(edge.width == Catch::Approx(letter.width + 4.0f * kDotOfLetter));
        CHECK(edge.left == Catch::Approx(letter.left - 2.0f * kDotOfLetter));
        CHECK(edge.top == Catch::Approx(letter.top + 2.0f * kDotOfLetter));

        const auto across = static_cast<int>(std::lround((letter.u1 - letter.u0) * wide));
        const auto down = static_cast<int>(std::lround((letter.v1 - letter.v0) * tall));
        int inked = 0;
        int covered = 0;
        for (int y = 0; y < down; ++y)
        {
            for (int x = 0; x < across; ++x)
            {
                if (!isInked(letter, x, y))
                    continue;

                ++inked;
                const bool isCovered = isInked(edge, x, y + 2) && isInked(edge, x + 4, y + 2) &&
                                       isInked(edge, x + 2, y) && isInked(edge, x + 2, y + 4);
                covered += isCovered ? 1 : 0;
            }
        }
        CHECK(inked > 0);
        CHECK(covered == inked);
    }
}

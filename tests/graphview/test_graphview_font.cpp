// The 3D graph's pixel font (src/graphview/draw/PixelFont.hpp): that borrowing it from Dear ImGui
// leaves the app's own Dear ImGui alone.

#include "graphview/draw/PixelFont.hpp"

#include <catch2/catch_test_macros.hpp>

#include <imgui.h>

#include <algorithm>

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

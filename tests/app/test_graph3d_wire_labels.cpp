// The label on a selected wire in the 3D graph's pane: when it's there, and that it's in the way of
// nothing. Its words and place: test_wire_labels.cpp.

#include "app/graph3d_several_desk.hpp"

#include <catch2/generators/catch_generators_all.hpp>
#include <imgui_internal.h>

#include <cstring>

using namespace gv;
using test::SeveralDesk;

namespace {

/// The windows that are open with this in their names.
auto BoxesOf(const char* part) -> std::vector<ImRect>
{
    std::vector<ImRect> found;
    for (const ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if (window->WasActive && std::strstr(window->Name, part) != nullptr)
            found.push_back(window->Rect());
    }
    return found;
}

/// Clicks the wire out of a node, and waits until its ends have turned.
void ClickWireFrom(SeveralDesk& desk, const std::string& node)
{
    const ImVec2 pin = desk.pane.OnPin(node);
    desk.Click({pin.x + 24.f, pin.y + 3.f});
    desk.pane.Frames(40);
}

} // namespace

TEST_CASE("3D graph: a clicked wire has a label, clear of the bar, until Esc", "[graph3d][label]")
{
    SeveralDesk desk(GENERATE(false, true));
    desk.pane.Frames(2);
    CHECK(BoxesOf("wire-label").empty());

    ClickWireFrom(desk, desk.video);
    const std::vector<ImRect> labels = BoxesOf("wire-label");
    REQUIRE(labels.size() == 1);
    REQUIRE_FALSE(BoxesOf("selection-bar").empty());
    for (const ImRect& bar : BoxesOf("selection-bar"))
        CHECK_FALSE(labels.front().Overlaps(bar));

    desk.pane.PressKey(ImGuiKey_Escape);
    desk.pane.Frames(40);
    CHECK(BoxesOf("wire-label").empty());
}

TEST_CASE("3D graph: a click goes through a wire's label", "[graph3d][label]")
{
    SeveralDesk desk;
    ClickWireFrom(desk, desk.video);
    REQUIRE(BoxesOf("wire-label").size() == 1);
    desk.Click(BoxesOf("wire-label").front().GetCenter());
    desk.pane.Frames(40);
    CHECK(BoxesOf("wire-label").empty()); // it was on the ground
}

TEST_CASE("3D graph: pointing at a pin has a tip", "[graph3d][label]")
{
    SeveralDesk desk;
    const auto hasTip = [&](ImVec2 at) {
        desk.pane.MoveTo(at);
        desk.pane.Frame();
        const ImGuiWindow* tip = ImGui::FindWindowByName("##Tooltip_00");
        return tip != nullptr && tip->WasActive;
    };
    CHECK(hasTip(desk.pane.OnPin(desk.video)));
    CHECK_FALSE(hasTip({25.f, 35.f}));
}

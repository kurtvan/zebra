// The right-click menus of a node and of a wire in the 3D graph: what's in them, that each item
// does what the 2D graph's does, and what a press that moves does instead.

#include "app/Deleting.hpp"
#include "app/SelectionEdits.hpp"
#include "app/graph3d_several_desk.hpp"

#include <catch2/generators/catch_generators_all.hpp>
#include <imgui_internal.h>

#include <cmath>
#include <cstring>

using namespace gv;
using graphview::NodeName;
using model::NodeType;
using test::PaneIn3D;
using test::SeveralDesk;

namespace {

auto Menu() -> ImGuiWindow*
{
    ImGuiContext& context = *ImGui::GetCurrentContext();
    if (context.OpenPopupStack.empty())
        return nullptr;
    return context.OpenPopupStack.back().Window;
}

/// Points at an item of the open menu. Nullopt: it hasn't got it, or it's greyed.
auto PointAtItem(PaneIn3D& pane, const char* name) -> std::optional<ImVec2>
{
    ImGuiWindow* menu = Menu();
    if (menu == nullptr)
        return std::nullopt;

    const ImGuiID item = ImHashStr("", 0, menu->GetID(name));
    const ImRect box = menu->Rect();
    for (float y = box.Min.y + 2.f; y < box.Max.y; y += 4.f)
    {
        const ImVec2 at{std::floor(box.Min.x + 20.f), std::floor(y)};
        pane.MoveTo(at);
        const ImGuiContext& now = *ImGui::GetCurrentContext();
        if (now.HoveredId == item && !now.HoveredIdIsDisabled)
            return at;
    }
    return std::nullopt;
}

auto Has(PaneIn3D& pane, const char* name) -> bool
{
    return PointAtItem(pane, name).has_value();
}

void Choose(PaneIn3D& pane, const char* name)
{
    const std::optional<ImVec2> at = PointAtItem(pane, name);
    INFO(name);
    REQUIRE(at);
    pane.Click(*at);
    pane.Frames(2);
}

void OpenMenuOf(SeveralDesk& desk, const std::string& node)
{
    desk.pane.RightClick(desk.OnTitle(node));
    REQUIRE(desk.pane.IsMenuOpen());
}

/// A place on the wire that leaves `from`.
auto OnWireFrom(const SeveralDesk& desk, const std::string& from) -> ImVec2
{
    const ImVec2 pin = desk.pane.OnPin(from);
    return {pin.x + 24.f, pin.y + 3.f};
}

/// The show as today's graph's Collapse or preview switch leaves it, node by node.
auto FileWith(const SeveralDesk& desk,
              const std::vector<std::string>& nodes,
              const std::function<void(model::Node&)>& change) -> std::string
{
    return desk.FileAfter([&](model::Graph& level) {
        for (const std::string& id : nodes)
            change(*level.Find(id));
    });
}

} // namespace

TEST_CASE("3D graph: a node's menu has what today's has, and the preview switch",
          "[graph3d][menus]")
{
    SeveralDesk desk(GENERATE(false, true));
    OpenMenuOf(desk, desk.middle);

    CHECK(Has(desk.pane, "Collapse"));
    CHECK(Has(desk.pane, "Hide Preview"));
    CHECK(Has(desk.pane, "Group"));
    CHECK(Has(desk.pane, "Delete"));
    CHECK_FALSE(Has(desk.pane, "Ungroup")); // it isn't a group
    CHECK_FALSE(Has(desk.pane, "Expand"));
    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.middle)});
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: a node's menu does each thing as one step", "[graph3d][menus]")
{
    SeveralDesk desk(GENERATE(false, true));
    const std::vector<std::string> one{desk.middle};
    const auto choose = [&](const std::string& on, const char* item) {
        OpenMenuOf(desk, on);
        Choose(desk.pane, item);
    };

    SECTION("Collapse")
    {
        choose(desk.middle, "Collapse");
        desk.CheckOneStep(FileWith(desk, one, [](model::Node& n) { n.expanded = false; }),
                          "Collapse Node");
    }
    SECTION("Hide Preview")
    {
        choose(desk.middle, "Hide Preview");
        desk.CheckOneStep(FileWith(desk, one, [](model::Node& n) { n.preview = false; }),
                          "Hide Preview");
    }
    SECTION("Group")
    {
        choose(desk.middle, "Group");
        desk.CheckOneStep(
            desk.FileAfter([&](model::Graph& level) { model::GroupNodes(level, one); }),
            "Group Nodes");
    }
    SECTION("Delete")
    {
        choose(desk.lfo, "Delete"); // nothing of a group leads to it, so it can go in there too
        desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) {
            app::DeleteFrom(level, {.nodes = {desk.lfo}});
        }),
                          "Delete Node");
    }
}

TEST_CASE("3D graph: a node's menu undoes what it did", "[graph3d][menus]")
{
    SeveralDesk desk;

    SECTION("Expand")
    {
        desk.show.Edit([&](model::Graph& g) { g.Find(desk.middle)->expanded = false; });
        desk.pane.Frames(2);
        OpenMenuOf(desk, desk.middle);
        CHECK_FALSE(Has(desk.pane, "Collapse"));
        Choose(desk.pane, "Expand");
        CHECK(desk.show.context.edits.back().label == "Expand Node");
        CHECK(desk.Level().Find(desk.middle)->expanded);
    }
    SECTION("Show Preview")
    {
        desk.show.Edit([&](model::Graph& g) { g.Find(desk.middle)->preview = false; });
        desk.pane.Frames(2);
        OpenMenuOf(desk, desk.middle);
        CHECK_FALSE(Has(desk.pane, "Hide Preview"));
        Choose(desk.pane, "Show Preview");
        CHECK(desk.show.context.edits.back().label == "Show Preview");
        CHECK(desk.Level().Find(desk.middle)->preview);
    }
    SECTION("Ungroup")
    {
        std::string group;
        desk.show.Edit([&](model::Graph& g) { group = model::GroupNodes(g, {desk.lfo}); });
        desk.pane.Frames(2);
        const std::string before = desk.show.File();
        const model::Performance grouped = desk.show.scene.performance;
        OpenMenuOf(desk, group);
        Choose(desk.pane, "Ungroup");

        model::Performance expected = grouped;
        app::UngroupEach(expected.scenes[0].graph, {group});
        CHECK(desk.show.File() == model::SerializePerformance(expected));
        CHECK(desk.show.context.edits.back().label == "Ungroup");
        desk.show.Undo();
        CHECK(desk.show.File() == before);
    }
}

TEST_CASE("3D graph: a right click on one of several selected is for all", "[graph3d][menus]")
{
    SeveralDesk desk(GENERATE(false, true));
    const std::vector<std::string> both{desk.video, desk.middle};
    desk.Select(both);
    OpenMenuOf(desk, desk.middle);
    CHECK(desk.pane.allSelected.size() == 2);

    SECTION("Collapse")
    {
        Choose(desk.pane, "Collapse");
        desk.CheckOneStep(FileWith(desk, both, [](model::Node& n) { n.expanded = false; }),
                          "Collapse Nodes");
    }
    SECTION("Hide Preview")
    {
        Choose(desk.pane, "Hide Preview");
        desk.CheckOneStep(FileWith(desk, both, [](model::Node& n) { n.preview = false; }),
                          "Hide Previews");
    }
    SECTION("Group")
    {
        Choose(desk.pane, "Group");
        desk.CheckOneStep(
            desk.FileAfter([&](model::Graph& level) { model::GroupNodes(level, both); }),
            "Group Nodes");
    }
}

TEST_CASE("3D graph: a node's menu deletes all that's selected", "[graph3d][menus]")
{
    SeveralDesk desk;
    const std::vector<std::string> both{desk.middle, desk.lfo};
    desk.Select(both);
    OpenMenuOf(desk, desk.lfo);
    Choose(desk.pane, "Delete");

    desk.CheckOneStep(
        desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, {.nodes = both}); }),
        "Delete Nodes");
}

TEST_CASE("3D graph: a node's menu arranges several, and one has nothing to arrange",
          "[graph3d][menus]")
{
    SeveralDesk desk;
    SECTION("one")
    {
        OpenMenuOf(desk, desk.middle);
        CHECK_FALSE(Has(desk.pane, "Arrange"));
    }
    SECTION("two")
    {
        desk.Select({desk.video, desk.middle});
        OpenMenuOf(desk, desk.middle);
        Choose(desk.pane, "Arrange");
        REQUIRE_FALSE(desk.show.context.edits.empty());
        CHECK(desk.show.context.edits.back().label == "Arrange");
        CHECK(desk.show.Steps() == 1);
    }
}

TEST_CASE("3D graph: a right click on a node that isn't selected picks it first",
          "[graph3d][menus]")
{
    SeveralDesk desk;
    desk.Select({desk.middle, desk.last});
    OpenMenuOf(desk, desk.lfo);

    CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.lfo)});
}

TEST_CASE("3D graph: the Viewport's menu can't delete or group it", "[graph3d][menus]")
{
    SeveralDesk desk;
    OpenMenuOf(desk, "viewport");

    CHECK(Has(desk.pane, "Collapse"));
    CHECK_FALSE(Has(desk.pane, "Delete"));
    CHECK_FALSE(Has(desk.pane, "Group"));
    CHECK(Has(desk.pane, "Hide Preview")); // it has a picture
}

TEST_CASE("3D graph: a number node's menu has no preview switch", "[graph3d][menus]")
{
    SeveralDesk desk;
    OpenMenuOf(desk, desk.lfo);

    CHECK_FALSE(Has(desk.pane, "Hide Preview")); // nothing to see in the 3D graph
}

TEST_CASE("3D graph: a right button that moves turns the node and opens nothing",
          "[graph3d][menus]")
{
    SeveralDesk desk;
    const ImVec2 at = desk.OnTitle(desk.middle);
    desk.pane.MoveTo(at);
    test::HoldButton(true, 1);
    desk.pane.Frame();
    desk.pane.MoveTo({at.x + 80.f, at.y});
    CHECK(desk.pane.Find(desk.middle).turn != 0.f);
    test::HoldButton(false, 1);
    desk.pane.Frames(3);

    CHECK_FALSE(desk.pane.IsMenuOpen());
    CHECK(desk.pane.allSelected.empty());
}

TEST_CASE("3D graph: a right click on a block's own control opens the block's menu",
          "[graph3d][menus]")
{
    SeveralDesk desk;
    desk.pane.ZoomTo(desk.Named(desk.lfo), "##shape", 1.f);
    const ImVec2 control = desk.pane.OnControl(desk.lfo, "##shape", 0.5f);
    desk.pane.allSelected.clear();
    desk.pane.selected.reset();
    desk.pane.Frames(2);

    SECTION("a click")
    {
        desk.pane.RightClick(control);
        CHECK(Has(desk.pane, "Collapse"));
        CHECK(desk.pane.allSelected == std::vector{desk.Named(desk.lfo)});
    }
    SECTION("a drag turns it instead")
    {
        desk.pane.MoveTo(control);
        test::HoldButton(true, 1);
        desk.pane.Frame();
        desk.pane.MoveTo({control.x + 80.f, control.y});
        CHECK(desk.pane.Find(desk.lfo).turn != 0.f);
        test::HoldButton(false, 1);
        desk.pane.Frames(3);
        CHECK_FALSE(desk.pane.IsMenuOpen());
    }
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: a wire's menu removes it", "[graph3d][menus]")
{
    SeveralDesk desk;
    const app::Deletion wire{.wires = {*desk.Level().WireInto(desk.middle, 0)}};

    desk.pane.RightClick(OnWireFrom(desk, desk.video));
    REQUIRE(desk.pane.IsMenuOpen());
    CHECK_FALSE(Has(desk.pane, "Delete")); // not a node's menu, and not the Add menu
    Choose(desk.pane, "Remove");

    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, wire); }),
                      "Delete Wire");
}

TEST_CASE("3D graph: a wire's menu is for all the selected wires", "[graph3d][menus]")
{
    SeveralDesk desk;
    const app::Deletion wires{
        .wires = {*desk.Level().WireInto(desk.middle, 0), *desk.Level().WireInto(desk.last, 0)}};
    desk.Click(OnWireFrom(desk, desk.video));
    desk.Click(OnWireFrom(desk, desk.middle), ImGuiMod_Shift);
    desk.pane.RightClick(OnWireFrom(desk, desk.middle));
    Choose(desk.pane, "Remove");

    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, wires); }),
                      "Delete Wires");
}

TEST_CASE("3D graph: a menu whose node is gone closes", "[graph3d][menus]")
{
    SeveralDesk desk;
    desk.Select({desk.middle, desk.lfo}); // so something stays selected
    OpenMenuOf(desk, desk.lfo);
    desk.show.Edit([&](model::Graph& g) { app::DeleteFrom(g, {.nodes = {desk.lfo}}); });
    desk.pane.Frames(3);

    CHECK_FALSE(desk.pane.IsMenuOpen());
}

TEST_CASE("3D graph: a click with Option on a wire takes it out", "[graph3d][menus]")
{
    SeveralDesk desk;
    const app::Deletion wire{.wires = {*desk.Level().WireInto(desk.middle, 0)}};

    desk.Click(OnWireFrom(desk, desk.video), ImGuiMod_Alt);
    desk.pane.Frames(2);

    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, wire); }),
                      "Delete Wire");
}

TEST_CASE("3D graph: a click with Option on nothing selects nothing", "[graph3d][menus]")
{
    SeveralDesk desk;
    desk.Select({desk.middle});
    const ImVec2 nothing{desk.pane.origin.x + 40.f, desk.pane.origin.y + 700.f};
    desk.Click(nothing, ImGuiMod_Alt);
    desk.pane.Frames(2);

    CHECK(desk.pane.allSelected.empty());
    CHECK(desk.show.File() == desk.before);
}

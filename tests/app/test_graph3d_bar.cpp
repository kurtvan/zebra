// The bar beside what's selected in the 3D graph: which buttons it has, that they do the same
// as the keys, and that there's never more than one.

#include "app/Deleting.hpp"
#include "app/Graph3DBarPlace.hpp"
#include "app/SelectionEdits.hpp"
#include "app/graph3d_several_desk.hpp"

#include <catch2/generators/catch_generators_all.hpp>
#include <imgui_internal.h>

#include <cmath>
#include <cstring>

using namespace gv;
using model::NodeType;
using test::PaneIn3D;
using test::SeveralDesk;

namespace {

/// The open ones whose name has this in it.
auto WindowsCalled(const char* part) -> std::vector<ImGuiWindow*>
{
    std::vector<ImGuiWindow*> found;
    for (ImGuiWindow* window : ImGui::GetCurrentContext()->Windows)
    {
        if (window->WasActive && std::strstr(window->Name, part) != nullptr)
            found.push_back(window);
    }
    return found;
}

auto Bar() -> ImGuiWindow*
{
    for (ImGuiWindow* window : WindowsCalled("selection-bar"))
    {
        const bool isItself = std::strstr(window->Name, "in-reach") == nullptr;
        if (isItself)
            return window;
    }
    return nullptr;
}

/// Points at a button of the bar. Returns where. Nullopt: it hasn't got it.
auto PointAtButton(PaneIn3D& pane, const char* name) -> std::optional<ImVec2>
{
    ImGuiWindow* bar = Bar();
    if (bar == nullptr)
        return std::nullopt;

    const ImGuiID button = bar->GetID(name);
    const ImRect box = bar->Rect();
    for (float x = box.Min.x + 2.f; x < box.Max.x; x += 6.f)
    {
        const ImVec2 at{std::floor(x), std::floor(box.Max.y - 12.f)};
        pane.MoveTo(at);
        if (ImGui::GetCurrentContext()->HoveredId == button)
            return at;
    }
    return std::nullopt;
}

void PressButton(PaneIn3D& pane, const char* name)
{
    const std::optional<ImVec2> at = PointAtButton(pane, name);
    INFO(name);
    REQUIRE(at);
    pane.Click(*at);
    pane.Frames(2);
}

} // namespace

TEST_CASE("3D graph: the bar deletes, copies and groups what's selected", "[graph3d][bar]")
{
    SeveralDesk desk(GENERATE(false, true));
    const std::vector<std::string> both{desk.middle, desk.lfo};
    desk.Select(both);
    desk.pane.Frames(2);

    SECTION("Delete")
    {
        PressButton(desk.pane, "Delete");
        CHECK(desk.pane.allSelected.empty());
        CHECK(Bar() == nullptr);
        desk.CheckOneStep(
            desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, {.nodes = both}); }),
            "Delete Nodes");
    }
    SECTION("Duplicate")
    {
        PressButton(desk.pane, "Duplicate");
        CHECK(desk.pane.allSelected.size() == 2);
        desk.CheckOneStep(
            desk.FileAfter([&](model::Graph& level) { app::CopyBeside(level, both); }),
            "Duplicate Nodes");
    }
    SECTION("Group")
    {
        PressButton(desk.pane, "Group");
        CHECK(desk.pane.allSelected.size() == 1);
        desk.CheckOneStep(
            desk.FileAfter([&](model::Graph& level) { model::GroupNodes(level, both); }),
            "Group Nodes");
    }
}

TEST_CASE("3D graph: the bar arranges several, and one has nothing to arrange", "[graph3d][bar]")
{
    SeveralDesk desk(GENERATE(false, true));
    desk.Select({desk.middle});
    desk.pane.Frames(2);
    CHECK_FALSE(PointAtButton(desk.pane, "Arrange"));

    const model::Node lfo = *desk.Level().Find(desk.lfo);
    desk.Click(desk.OnTitle(desk.video), ImGuiMod_Shift);
    desk.pane.Frames(2);
    PressButton(desk.pane, "Arrange");
    CHECK(desk.show.context.edits.back().label == "Arrange");
    CHECK(desk.show.Steps() == 1);
    CHECK(*desk.Level().Find(desk.lfo) == lfo);
    CHECK(desk.pane.allSelected.size() == 2);
}

TEST_CASE("3D graph: the bar deletes the wires that are selected", "[graph3d][bar]")
{
    SeveralDesk desk;
    const app::Deletion wire{.wires = {*desk.Level().WireInto(desk.middle, 0)}};
    const ImVec2 pin = desk.pane.OnPin(desk.video);
    desk.Click({pin.x + 24.f, pin.y + 3.f});
    desk.pane.Frames(2);

    CHECK_FALSE(PointAtButton(desk.pane, "Duplicate"));
    CHECK_FALSE(PointAtButton(desk.pane, "Group"));
    PressButton(desk.pane, "Delete");

    desk.CheckOneStep(desk.FileAfter([&](model::Graph& level) { app::DeleteFrom(level, wire); }),
                      "Delete Wire");
}

TEST_CASE("3D graph: the bar turns the blocks at the selected wires' ends", "[graph3d][bar]")
{
    SeveralDesk desk;
    const auto turnOf = [&](const std::string& id) { return desk.pane.Find(id).turn; };
    desk.Select({desk.middle});
    desk.pane.Frames(2);
    CHECK_FALSE(PointAtButton(desk.pane, "Turn"));

    const ImVec2 pin = desk.pane.OnPin(desk.video);
    desk.Click({pin.x + 24.f, pin.y + 3.f}); // the click turns them too
    desk.pane.Frames(12);
    CHECK(turnOf(desk.video) < 0.f);
    CHECK(turnOf(desk.middle) > 0.f);
    CHECK(turnOf(desk.last) == 0.f);

    PressButton(desk.pane, "Turn");
    desk.pane.Frames(12);
    CHECK(turnOf(desk.video) == 0.f);
    CHECK(turnOf(desk.middle) == 0.f);

    PressButton(desk.pane, "Turn");
    desk.pane.Frames(12);
    CHECK(turnOf(desk.video) < 0.f);
    CHECK(turnOf(desk.middle) > 0.f);
    CHECK(desk.show.File() == desk.before); // it's no edit
    CHECK(desk.show.context.edits.empty());
}

TEST_CASE("3D graph: the bar only has what fits", "[graph3d][bar]")
{
    SECTION("nothing is selected")
    {
        SeveralDesk desk;
        CHECK(Bar() == nullptr);
    }
    SECTION("the Viewport can't be copied, grouped or deleted")
    {
        SeveralDesk desk;
        desk.Select({"viewport"});
        desk.pane.Frames(2);
        CHECK(Bar() == nullptr);

        desk.Click(desk.OnTitle(desk.lfo), ImGuiMod_Shift);
        desk.pane.Frames(2);
        CHECK(PointAtButton(desk.pane, "Delete"));
        CHECK_FALSE(PointAtButton(desk.pane, "Group"));
    }
    SECTION("nor can a group's own pins")
    {
        SeveralDesk desk(true);
        desk.Click(desk.OnTitle(graphview::kOutputsNode));
        desk.pane.Frames(2);
        CHECK(Bar() == nullptr);
    }
    SECTION("a box is being dragged")
    {
        SeveralDesk desk;
        desk.Select({desk.lfo});
        desk.pane.Frames(2);
        REQUIRE(Bar() != nullptr);
        const ImVec2 ground{desk.pane.origin.x + 5.f, desk.pane.origin.y + 700.f};
        desk.pane.Press(ground);
        desk.pane.MoveTo({ground.x + 80.f, ground.y - 60.f});
        desk.pane.Frame();
        CHECK(Bar() == nullptr);
    }
}

TEST_CASE("3D graph: the bar stays in the pane, and off what's selected if there's room",
          "[graph3d][bar]")
{
    SeveralDesk desk;
    const ImRect pane{
        desk.pane.origin,
        {desk.pane.origin.x + desk.pane.size.x, desk.pane.origin.y + desk.pane.size.y}};
    desk.Select({desk.middle});
    desk.pane.Frames(2);
    REQUIRE(Bar() != nullptr);
    const auto edgeOf = [&](float up) {
        const graphview::Node& node = desk.pane.Find(desk.middle);
        return desk.pane.On(node, {0.f, node.half.y * up, node.half.z}).y;
    };
    CHECK(Bar()->Rect().Min.y >= edgeOf(-1.f)); // under it
    CHECK(pane.Contains(Bar()->Rect()));

    const ImVec2 ground{pane.Min.x + 600.f, pane.Min.y + 60.f};
    desk.pane.SpaceDrag(ground, {ground.x, ground.y + pane.Max.y - 10.f - edgeOf(-1.f)});
    desk.pane.Frames(2);
    CHECK(Bar()->Rect().Max.y <= edgeOf(1.f)); // there's no room under it now
    CHECK(pane.Contains(Bar()->Rect()));

    desk.PressCommand(ImGuiKey_A);
    desk.pane.MoveTo(desk.pane.On(desk.pane.Find(desk.middle), {}));
    desk.pane.pinch = 4.f; // they go far out of the pane
    desk.pane.Frames(3);
    REQUIRE(Bar() != nullptr);
    CHECK(pane.Contains(Bar()->Rect()));
}

TEST_CASE("3D graph: a press on the bar does nothing to a scene that's shown right after it",
          "[graph3d][bar]")
{
    SeveralDesk desk;
    desk.Select({desk.middle});
    desk.pane.Frames(2);
    const std::optional<ImVec2> at = PointAtButton(desk.pane, "Delete");
    REQUIRE(at);
    desk.pane.Press(*at);
    desk.pane.LetGo(); // the button takes it now, and the graph in the next frame

    SECTION("another scene")
    {
        desk.pane.scene = "another";
    }
    SECTION("the same one, after a pause")
    {
        for (int frame = 0; frame < 3; ++frame)
        {
            ImGui::NewFrame();
            ImGui::EndFrame();
        }
    }
    desk.pane.Frames(3);
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: the view still moves with the pointer on the bar", "[graph3d][bar]")
{
    SeveralDesk desk;
    desk.Select({desk.middle});
    desk.pane.Frames(2);
    REQUIRE(PointAtButton(desk.pane, "Delete"));
    const float wide = desk.pane.ScaleOf(desk.pane.Find(desk.middle));

    desk.pane.pinch = 1.5f;
    desk.pane.Frames(3);
    CHECK(desk.pane.ScaleOf(desk.pane.Find(desk.middle)) > wide * 1.3f);
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: a selected preset's own buttons are in the same bar", "[graph3d][bar]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string another = scene.Add(NodeType::MilkdropPreset);
    scene.Node(another).x = 700.f;
    scene.Node(scene.Add(NodeType::Lfo)).x = 4000.f; // so that the view can go far enough
    test::OpenShow show(scene);
    const library::Library none;
    show.context.presetLibrary = &none;
    PaneIn3D pane(show);
    pane.ZoomTo({.node = preset}, "##stepping", 0.25f);

    const std::vector<ImGuiWindow*> own = WindowsCalled("in-reach");
    REQUIRE(own.size() == 1);
    REQUIRE(Bar() != nullptr);
    CHECK(own.front()->ParentWindow == Bar());
    CHECK(PointAtButton(pane, "Delete"));

    const graphview::Node& second = pane.Find(another);
    const ImVec2 title = pane.On(second, TitleAt(second) + graphview::Vec3{4.f, 4.f, 0.f});
    for (const bool isAdded : {true, false})
    {
        pane.HoldKey(ImGuiMod_Shift);
        pane.Click(title);
        pane.HoldKey(ImGuiMod_Shift, false);
        pane.Frames(2);
        REQUIRE(pane.allSelected.size() == (isAdded ? 2 : 1));
        CHECK(WindowsCalled("in-reach").size() == (isAdded ? 0 : 1)); // whose would it be?
    }

    pane.MoveTo(pane.On(pane.Find(preset), {}));
    pane.pinch = 4.f; // its own are as easy to press
    pane.Frames(3);
    CHECK(WindowsCalled("in-reach").empty());
    CHECK(Bar() != nullptr);
}

TEST_CASE("3D graph: twenty nodes are picked, copied and moved with two drags and a press",
          "[graph3d][bar]")
{
    constexpr int kNodes = 20;
    test::NodeScene scene;
    scene.Node("viewport").x = 3000.f;
    std::vector<std::string> first;
    for (int i = 0; i < kNodes; ++i)
    {
        first.push_back(scene.Add(NodeType::Lfo));
        scene.Node(first.back()).x = static_cast<float>(i % 5) * 500.f;
        scene.Node(first.back()).y = static_cast<float>(i / 5) * 600.f;
    }
    test::OpenShow show(scene);
    PaneIn3D pane(show);
    const auto corner = [&](const std::string& id, float right) {
        const graphview::Node& node = pane.Find(id);
        return pane.On(node, {node.half.x * right, -node.half.y * right, 0.f});
    };

    const ImVec2 topLeft = corner(first.front(), -1.f);
    const ImVec2 bottomRight = corner(first.back(), 1.f);
    pane.Drag({bottomRight.x + 8.f, bottomRight.y + 8.f}, {topLeft.x - 8.f, topLeft.y - 8.f});
    REQUIRE(pane.allSelected.size() == kNodes);

    pane.Frames(2);
    PressButton(pane, "Duplicate");
    const std::vector<graphview::NodeName> copies = pane.allSelected;
    REQUIRE(copies.size() == kNodes);
    const model::Graph before = show.scene.performance.scenes[0].graph;

    const ImVec2 hold = corner(copies.back().node, 0.9f);
    pane.Drag(hold, {hold.x + 60.f, hold.y + 40.f});

    const model::Graph& after = show.scene.performance.scenes[0].graph;
    const float across = after.Find(copies.back().node)->x - before.Find(copies.back().node)->x;
    CHECK(across > 10.f);
    for (const graphview::NodeName& copy : copies)
        CHECK(std::abs(after.Find(copy.node)->x - before.Find(copy.node)->x - across) < 0.01f);
    for (const std::string& id : first)
        CHECK(after.Find(id)->x == before.Find(id)->x);
    CHECK(show.Steps() == 2);
}

TEST_CASE("3D graph: the bar keeps off the block under what's selected", "[graph3d][bar]")
{
    test::NodeScene scene;
    const std::string upper = scene.Add(NodeType::Contrast);
    const std::string lower = scene.Add(NodeType::Contrast);
    scene.Node("viewport").x = 1200.f;
    test::OpenShow show(scene);
    const float tall = 2.f * PaneIn3D(show).Find(upper).half.y / graphview::kUnitsPerCanvasPoint;
    show.Edit([&](model::Graph& graph) { graph.Find(lower)->y = tall + 20.f; });
    PaneIn3D pane(show);
    pane.allSelected = {{{}, upper}};
    pane.selected = pane.allSelected.front();
    pane.Frames(3);

    REQUIRE(Bar() != nullptr);
    const ImRect bar = Bar()->Rect();
    for (const std::string& id : {upper, lower})
    {
        const graphview::Node& node = pane.Find(id);
        const ImVec2 from = pane.On(node, {-node.half.x, node.half.y, 0.f});
        const ImVec2 to = pane.On(node, {node.half.x, -node.half.y, 0.f});
        CHECK_FALSE(bar.Overlaps({from, to}));
    }
}

TEST_CASE("3D graph: the bar covers no block, or else rather its sliders than its title",
          "[graph3d][bar]")
{
    graphview::Graph graph;
    graph.levels.resize(1);
    std::vector<graphview::Front> fronts;
    const auto add = [&](const graphview::Rect& box, bool isStraight = true) {
        const int node = static_cast<int>(fronts.size());
        fronts.push_back({.node = node, .box = box, .scale = 1.f, .isStraight = isStraight});
        graph.levels[0].nodes.push_back(
            {.half = {(box.right - box.left) * 0.5f, (box.top - box.bottom) * 0.5f, 46.f}});
    };
    const auto place = [&](const graphview::Rect& picked) {
        const graphview::Rect bar =
            app::PlaceBar({graph, 0, fronts, picked, 1240.f, 800.f}, 200.f, 34.f);
        CHECK_FALSE(Overlap(bar, picked));
        return bar;
    };

    SECTION("a tall one is at the right, and there's room at the left")
    {
        const graphview::Rect picked{500.f, 300.f, 600.f, 500.f};
        const graphview::Rect tall{620.f, 100.f, 860.f, 700.f};
        add(picked);
        add(tall);
        CHECK_FALSE(Overlap(place(picked), tall));
    }
    SECTION("they're all round it")
    {
        const graphview::Rect picked{500.f, 300.f, 740.f, 500.f};
        const graphview::Rect under{500.f, 60.f, 740.f, 296.f};
        const graphview::Rect over{500.f, 504.f, 740.f, 760.f};
        add(picked);
        add(under);
        add(over);
        add({200.f, 60.f, 496.f, 760.f}, false); // turned, at both sides
        add({744.f, 60.f, 1040.f, 760.f}, false);
        const graphview::Rect bar = place(picked);
        CHECK_FALSE(Overlap(bar, under)); // its title is right there
        CHECK(Overlap(bar, over));
        CHECK(bar.top < over.top - 100.f);
    }
}

TEST_CASE("3D graph: a Library file let go on the bar does nothing", "[graph3d][bar]")
{
    SeveralDesk desk;
    desk.pane.size = {600.f, 330.f};
    desk.PressCommand(ImGuiKey_A);
    desk.pane.MoveTo(desk.pane.On(desk.pane.Find(desk.video), {}));
    for (int times = 0; times < 2; ++times) // so near that the bar can only be on them
    {
        desk.pane.pinch = 5.f;
        desk.pane.Frames(3);
    }
    const auto onVideo = [&](float across, float up) {
        const graphview::Node& node = desk.pane.Find(desk.video);
        return desk.pane.On(node, {node.half.x * across, node.half.y * up, 0.f});
    };
    desk.pane.Scroll(onVideo(0.f, 0.f), {desk.pane.origin.x + 300.f, desk.pane.origin.y + 165.f});

    REQUIRE(Bar() != nullptr);
    const ImRect bar = Bar()->Rect();
    const ImVec2 onBar{std::floor(bar.Min.x + 4.f), std::floor(bar.Min.y + 4.f)};
    REQUIRE(ImRect(onVideo(-1.f, 1.f), onVideo(1.f, -1.f)).Contains(onBar));
    const ImVec2 beside{onBar.x, bar.Min.y - 20.f};
    REQUIRE(ImRect(onVideo(-1.f, 1.f), onVideo(1.f, -1.f)).Contains(beside));

    desk.pane.DragFromLibrary("/media/waves.mp4", beside);
    CHECK(desk.pane.outlined); // the video's block, which would play it
    desk.pane.MoveTo(onBar);
    desk.pane.Frame();
    CHECK_FALSE(desk.pane.outlined);
    desk.pane.LetGo();
    desk.pane.Frames(3);
    CHECK(desk.show.File() == desk.before);
}

// Taking wires in the 3D graph's pane, with the mouse: the pin that a press would take stands out
// as the pointer comes near, and nothing does while the press would be for something else.

#include "app/graph3d_bench.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_all.hpp>

using namespace gv;
using test::PaneIn3D;

namespace {

/// A video wired to a Contrast, and an LFO by itself. In a group, or not.
struct GrabDesk {
    test::NodeScene scene{};
    std::string video{scene.Add(model::NodeType::VideoSource)};
    std::string contrast{scene.Add(model::NodeType::Contrast)};
    std::string lfo{scene.Add(model::NodeType::Lfo)};
    std::vector<std::string> path{};
    test::OpenShow show;
    PaneIn3D pane{show};
    std::string before{show.File()};

    explicit GrabDesk(bool inGroup = false)
        : path(Build(inGroup))
        , show(scene)
    {
        show.context.openFolds.insert(lfo + ":more"); // the rest of its sliders, under its display
        pane.Frame();
        if (inGroup)
            pane.OpenGroup(path.front());
    }

    auto Build(bool inGroup) -> std::vector<std::string>
    {
        scene.Node("viewport").x = 1500.f;
        scene.Node(contrast).x = 500.f;
        scene.Node(lfo).x = 500.f;
        scene.Node(lfo).y = 700.f;
        model::Connect(scene.Graph(), video, contrast, 0);
        if (!inGroup)
            return {};
        return {model::GroupNodes(scene.Graph(), {video, contrast, lfo})};
    }
};

auto IsHand() -> bool
{
    return ImGui::GetMouseCursor() == ImGuiMouseCursor_Hand;
}

/// Those that stand out, each with its node.
auto FindLitRows(const PaneIn3D& pane) -> std::vector<std::string>
{
    std::vector<std::string> lit;
    const auto level = static_cast<std::size_t>(pane.PlacedHere().level);
    for (const graphview::Node& node : pane.artist.graph.levels[level].nodes)
    {
        for (const graphview::Row& row : node.rows)
        {
            if (row.isLit)
                lit.push_back(node.id + " " + row.id);
        }
    }
    return lit;
}

} // namespace

TEST_CASE("3D graph: the pin that a press takes lights up as the pointer nears it",
          "[graph3d][grabbing]")
{
    GrabDesk desk(GENERATE(false, true));
    const ImVec2 output = desk.pane.OnPin(desk.lfo);
    const ImVec2 near{output.x + 16.f, output.y - 6.f};

    desk.pane.MoveTo({output.x + 90.f, output.y});
    CHECK_FALSE(desk.pane.artist.lit);
    CHECK_FALSE(IsHand());

    desk.pane.MoveTo(near);
    REQUIRE(desk.pane.artist.lit);
    CHECK(desk.pane.artist.lit->pins == std::vector{desk.pane.PinOf(desk.lfo, "")});
    CHECK(desk.pane.artist.lit->wire < 0); // a new one would start there
    CHECK(IsHand());

    desk.pane.Press(near);
    REQUIRE(desk.pane.artist.wire);
    CHECK(desk.pane.artist.wire->fixed == desk.pane.PinOf(desk.lfo, ""));
    desk.pane.LetGo();
    CHECK(desk.show.File() == desk.before);
}

TEST_CASE("3D graph: an input's wire lights up with it if a press would pick that up",
          "[graph3d][grabbing]")
{
    GrabDesk desk;
    const ImVec2 input = desk.pane.OnPin(desk.contrast, "in:0");

    desk.pane.MoveTo({input.x - 6.f, input.y});
    REQUIRE(desk.pane.artist.lit);
    CHECK(desk.pane.artist.lit->wire >= 0);
    CHECK(desk.pane.artist.lit->pins == std::vector{desk.pane.PinOf(desk.contrast, "in:0")});

    desk.pane.Press({input.x - 6.f, input.y});
    REQUIRE(desk.pane.artist.wire);
    CHECK(desk.pane.artist.wire->lifted >= 0);
    desk.pane.LetGo();
}

TEST_CASE("3D graph: no pin lights up while a press would be for something else",
          "[graph3d][grabbing]")
{
    GrabDesk desk;
    const ImVec2 output = desk.pane.OnPin(desk.lfo);
    const ImVec2 near{output.x + 12.f, output.y};
    desk.pane.MoveTo(near);
    REQUIRE(desk.pane.artist.lit);

    SECTION("Space moves the view")
    {
        desk.pane.HoldKey(ImGuiKey_Space);
        desk.pane.Frame();
        CHECK_FALSE(desk.pane.artist.lit);
        CHECK_FALSE(IsHand());
        desk.pane.HoldKey(ImGuiKey_Space, false);
    }
    SECTION("a menu is open")
    {
        desk.pane.opensMenu = true;
        desk.pane.Frames(3);
        CHECK_FALSE(desk.pane.artist.lit);
    }
    SECTION("a box is dragged over it")
    {
        const ImVec2 ground{output.x + 90.f, output.y + 60.f};
        desk.pane.Press(ground);
        desk.pane.MoveTo(near);
        CHECK_FALSE(desk.pane.artist.lit);
        CHECK_FALSE(IsHand());
    }
}

TEST_CASE("3D graph: no pin lights up under a node's own control", "[graph3d][grabbing]")
{
    const auto type = static_cast<model::NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    if (type == model::NodeType::Viewport)
        return;

    test::NodeScene scene;
    const std::string node = scene.Add(type);
    scene.Node(scene.Add(model::NodeType::Lfo)).x = 3000.f; // so that the view can go far enough
    test::OpenShow show(scene);
    PaneIn3D pane(show);
    CAPTURE(node);
    if (pane.Find(node).rows.empty())
        return;
    pane.ZoomTo({.node = node}, pane.Find(node).rows.front().id, 0.42f); // about the least

    for (const graphview::Row& row : std::vector(pane.Find(node).rows))
    {
        if (!row.isControlDrawn)
            continue;

        INFO(row.id);
        const graphview::Node& shown = pane.Find(node);
        const graphview::Rect box = ControlBoxOf(shown, PaneIn3D::RowOf(shown, row.id));
        for (const float across : {box.left + 3.f, box.right - 3.f}) // over a point in
        {
            for (float up = box.bottom + 3.f; up < box.top - 3.f; up += 6.f)
            {
                pane.MoveTo(pane.On(pane.Find(node), {across, up, shown.half.z}));
                CHECK_FALSE(pane.artist.lit);
            }
        }
    }
}

TEST_CASE("3D graph: the slider or heading that a press is for has a frame", "[graph3d][grabbing]")
{
    GrabDesk desk(GENERATE(false, true));
    PaneIn3D& pane = desk.pane;
    const auto& rows = pane.Find(desk.lfo).rows;
    const std::string slider =
        std::ranges::find_if(rows, [](const auto& row) { return row.setting >= 0; })->id;

    const ImVec2 onSlider = pane.OnSlider(desk.lfo, slider, 0.3f);
    pane.MoveTo(onSlider);
    CHECK(FindLitRows(pane) == std::vector{desk.lfo + " " + slider});

    // It stays lit in the hand, also with the pointer off it, and the press was for it.
    pane.Press(onSlider);
    pane.MoveTo({onSlider.x + 30.f, onSlider.y + 60.f});
    CHECK(FindLitRows(pane) == std::vector{desk.lfo + " " + slider});
    pane.LetGo();
    CHECK(desk.show.File() != desk.before);

    pane.MoveTo(pane.OnPin(desk.lfo));
    CHECK(pane.artist.lit);
    CHECK(FindLitRows(pane).empty());
}

TEST_CASE("3D graph: no slider has a frame with a key down that has a press pick its node",
          "[graph3d][grabbing]")
{
    GrabDesk desk(false);
    PaneIn3D& pane = desk.pane;
    const auto& rows = pane.Find(desk.lfo).rows;
    const std::string slider =
        std::ranges::find_if(rows, [](const auto& row) { return row.setting >= 0; })->id;
    const ImVec2 onSlider = pane.OnSlider(desk.lfo, slider, 0.3f);
    pane.MoveTo(onSlider);
    REQUIRE(!FindLitRows(pane).empty());
    const auto before = desk.show.scene.Node(desk.lfo).params;

    const ImGuiKey key = GENERATE(ImGuiMod_Shift, ImGuiMod_Super, ImGuiMod_Ctrl);
    pane.HoldKey(key);
    pane.Frame();
    CHECK(FindLitRows(pane).empty());

    pane.Drag(onSlider, {onSlider.x + 30.f, onSlider.y});
    pane.HoldKey(key, false);
    CHECK(desk.show.scene.Node(desk.lfo).params == before);
}

TEST_CASE("3D graph: '+ 9 more' has a frame when a press would open it", "[graph3d][grabbing]")
{
    test::NodeScene scene;
    const std::string particles = scene.Add(model::NodeType::Particles);
    test::OpenShow show(scene);
    PaneIn3D pane(show);
    const graphview::Node& node = pane.Find(particles);
    const float top = RowTop(node, PaneIn3D::RowOf(node, graphview::kMoreRow));
    const ImVec2 onMore = pane.On(node, {0.f, top - 8.f, node.half.z});

    pane.MoveTo(onMore);
    CHECK(FindLitRows(pane) == std::vector{particles + " " + graphview::kMoreRow});
    pane.Click(onMore);
    CHECK(pane.Find(particles).showsMore);
}

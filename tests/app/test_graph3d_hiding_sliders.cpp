// Hiding the sliders in the 3D graph: a button on each block and H for all of them leave the title,
// the picture, the pins and the wires. It's no edit of the show.

#include "app/Settings.hpp"
#include "app/graph3d_bench.hpp"
#include "graphview/FaceWords.hpp"
#include "graphview/checks.hpp"
#include "model/Groups.hpp"

#include <catch2/generators/catch_generators_range.hpp>

#include <filesystem>
#include <unistd.h>

using namespace gv;
using model::NodeType;
using test::OpenShow;
using test::PaneIn3D;

namespace {

auto OnSlidersButton(const PaneIn3D& pane, const std::string& id) -> ImVec2
{
    const graphview::Node& node = pane.Find(id);
    REQUIRE(HasSlidersButton(node));
    const graphview::Rect box = SlidersButtonBox(node);
    return pane.On(node,
                   {(box.left + box.right) * 0.5f, (box.bottom + box.top) * 0.5f, node.half.z});
}

/// How many of a node's sliders, options and controls are there to be used.
auto CountUsable(const graphview::Node& node) -> long
{
    return std::ranges::count_if(
        node.rows, [](const graphview::Row& row) { return !row.isHidden && !IsPort(row); });
}

/// An LFO that moves a Particles node, both clear of the Viewport.
struct WiredDesk {
    test::NodeScene scene{};
    std::string lfo{scene.Add(NodeType::Lfo)};
    std::string particles{scene.Add(NodeType::Particles)};

    WiredDesk()
    {
        scene.Node(lfo).x = -300.f;
        scene.Node(particles).x = 420.f;
        const int setting = model::ParamInput(scene.Node(particles), 0);
        REQUIRE(model::Connect(scene.Graph(), lfo, particles, setting));
    }
};

} // namespace

TEST_CASE("3D graph: a block's button hides its sliders and brings them back, and is no edit",
          "[graph3d][hiding]")
{
    WiredDesk desk;
    OpenShow show(desk.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const int steps = show.Steps();
    const long usable = CountUsable(pane.Find(desk.particles));
    const long others = CountUsable(pane.Find(desk.lfo));
    const std::size_t wires = pane.artist.graph.levels[0].wires.size();
    REQUIRE(usable > 0);

    pane.Click(OnSlidersButton(pane, desk.particles));
    pane.Frame();
    const graphview::Node& bare = pane.Find(desk.particles);
    CHECK(CountUsable(bare) == 0);
    CHECK(bare.half.y * 2.f == bare.faceTall); // only the picture
    CHECK(CountUsable(pane.Find(desk.lfo)) == others);
    CHECK(pane.artist.graph.levels[0].wires.size() == wires);
    CHECK(show.File() == before);
    CHECK(show.Steps() == steps);

    pane.Frames(30); // else the next click is a double one
    pane.Click(OnSlidersButton(pane, desk.particles));
    pane.Frame();
    CHECK(CountUsable(pane.Find(desk.particles)) == usable);
    CHECK(show.File() == before);
    CHECK(show.Steps() == steps);
}

TEST_CASE("3D graph: H hides the sliders on every block, and then shows them all",
          "[graph3d][hiding]")
{
    WiredDesk desk;
    const std::string inside = desk.scene.Add(NodeType::Noise);
    const std::string group = model::GroupNodes(desk.scene.Graph(), {inside});
    REQUIRE_FALSE(group.empty());
    OpenShow show(desk.scene);
    PaneIn3D pane(show);
    const std::string before = show.File();
    const int steps = show.Steps();
    const auto countShown = [&] {
        long shown = 0;
        for (const graphview::Level& level : pane.artist.graph.levels)
        {
            shown += std::ranges::count_if(level.nodes, [](const graphview::Node& node) {
                return HasSlidersButton(node) && !node.hidesSliders;
            });
        }
        return shown;
    };
    const long all = countShown();
    REQUIRE(all >= 3); // the one in the group too

    // One that's hidden already is hidden with the others, and comes back with them.
    if (GENERATE(false, true))
        pane.Click(OnSlidersButton(pane, desk.particles));
    pane.MoveTo({pane.origin.x + 5.f, pane.origin.y + pane.size.y - 5.f});

    pane.PressKey(ImGuiKey_H);
    pane.Frame();
    CHECK(countShown() == 0);
    CHECK(pane.hidesSliders);

    pane.PressKey(ImGuiKey_H);
    pane.Frame();
    CHECK(countShown() == all);
    CHECK_FALSE(pane.hidesSliders);
    CHECK(show.File() == before);
    CHECK(show.Steps() == steps);
}

TEST_CASE("3D graph: H is for the graph only if its pane has the keyboard", "[graph3d][hiding]")
{
    WiredDesk desk;
    OpenShow show(desk.scene);
    PaneIn3D pane(show);
    pane.MoveTo({pane.origin.x + 5.f, pane.origin.y + pane.size.y - 5.f});
    REQUIRE(pane.pane.IsPointerOver());

    ImGui::SetWindowFocus(nullptr);
    pane.PressKey(ImGuiKey_H);
    pane.Frame();
    CHECK_FALSE(pane.hidesSliders);

    ImGui::SetWindowFocus("Graph");
    pane.PressKey(ImGuiKey_H);
    pane.Frame();
    CHECK(pane.hidesSliders);
}

TEST_CASE("3D graph: a node with inputs only has no button, also if they don't all fit",
          "[graph3d][hiding]")
{
    graphview::Node node{.title = "Many",
                         .half = {graphview::HalfWidthFor(16.f / 9.f, graphview::kHalfWidth), 60.f,
                                  graphview::kHalfThickness},
                         .screen = graphview::Screen::Picture,
                         .screenShape = 16.f / 9.f};
    for (int i = 0; i < 40; ++i)
        node.rows.push_back(
            {.name = "In", .input = graphview::Carries::Picture, .id = "in:" + std::to_string(i)});
    LayOutRows(node);
    REQUIRE(node.rows.back().id == graphview::kMoreRow);
    CHECK_FALSE(HasSlidersButton(node));
}

TEST_CASE("3D graph: with H on, a block's own button shows its sliders", "[graph3d][hiding]")
{
    WiredDesk desk;
    OpenShow show(desk.scene);
    PaneIn3D pane(show);
    pane.hidesSliders = true;
    pane.Frame();
    REQUIRE(CountUsable(pane.Find(desk.lfo)) == 0);

    pane.Click(OnSlidersButton(pane, desk.lfo));
    pane.Frame();
    CHECK(CountUsable(pane.Find(desk.lfo)) > 0);
    CHECK(CountUsable(pane.Find(desk.particles)) == 0);
}

TEST_CASE("3D graph: with its sliders hidden, every node keeps its inputs, output and wires",
          "[graph3d][hiding]")
{
    const auto type = static_cast<NodeType>(GENERATE(range(0, model::kNodeTypeCount)));
    if (type == NodeType::Viewport)
        return;

    test::NodeScene scene;
    const std::string id = scene.Add(type);
    OpenShow show(scene);
    PaneIn3D pane(show, GENERATE(true, false));
    CAPTURE(id);
    const auto findPorts = [&] {
        std::vector<std::string> ports;
        const graphview::Node& node = pane.Find(id);
        const graphview::Level& level = pane.artist.graph.levels[0];
        const auto place = static_cast<int>(&node - level.nodes.data());
        for (const graphview::Pin& pin : PinsOf(level, place))
        {
            const bool isSettings =
                pin.row >= 0 && !IsPort(node.rows[static_cast<std::size_t>(pin.row)]);
            if (!isSettings)
                ports.push_back(pin.row < 0 ? "" : node.rows[static_cast<std::size_t>(pin.row)].id);
        }
        return ports;
    };
    const std::vector<std::string> before = findPorts();

    pane.hidesSliders = true;
    pane.Frame();
    CHECK(findPorts() == before);

    const graphview::Level& level = pane.artist.graph.levels[0];
    const graphview::Node& node = pane.Find(id);
    CheckFace(pane.artist.graph, node);
    CheckPins(level, static_cast<int>(&node - level.nodes.data()));
    for (const graphview::Row& row : node.rows)
        CHECK_FALSE(row.isControlDrawn);
}

TEST_CASE("3D graph: that sliders are hidden is remembered by the app", "[graph3d][hiding]")
{
    const std::filesystem::path file =
        std::filesystem::temp_directory_path() /
        ("gv_test_hidden_sliders_" + std::to_string(getpid()) + ".json");
    CHECK_FALSE(app::Settings{}.hidesSliders);

    app::Settings settings;
    settings.hidesSliders = true;
    settings.Save(file);
    CHECK(app::Settings::Load(file).hidesSliders);
    std::filesystem::remove(file);
}

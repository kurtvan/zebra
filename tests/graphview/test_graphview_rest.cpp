// What has no room on a node's picture in the 3D graph (graphview/LayOutRows.cpp): it waits behind
// "+ 9 more", and hangs under the picture once that's opened.

#include "graphview/checks.hpp"
#include "graphview/desk.hpp"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <string>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

/// A picture of this shape with a heading and this many settings, each with an input. Those in
/// `wired` have a wire in.
auto MakePictured(float shape, int settings, const std::vector<int>& wired = {}) -> Graph
{
    Graph graph;
    Node node{.title = "Clouds",
              .half = {HalfWidthFor(shape, kHalfWidth), 60.0f, kHalfThickness},
              .screen = Screen::Picture,
              .screenShape = shape,
              .output = Carries::Picture};
    node.rows.push_back({.name = "Texture", .input = Carries::Picture, .id = "in"});
    for (int i = 0; i < settings; ++i)
    {
        const bool isWired = std::ranges::find(wired, i) != wired.end();
        graph.settings.push_back({.value = 0.5f, .number = "0.50"});
        node.rows.push_back({.name = "Setting",
                             .setting = i,
                             .input = Carries::Number,
                             .hasAmount = isWired,
                             .isWired = isWired,
                             .id = "set:" + std::to_string(i)});
    }
    node.rows.push_back(
        {.name = "Colours", .kind = Row::Kind::Heading, .id = "fold:Colours", .value = "3"});
    LayOutRows(node);
    graph.levels = {{.nodes = {node}}};
    return graph;
}

auto NodeOf(Graph& graph) -> Node&
{
    return graph.levels[0].nodes[0];
}

auto RowCalled(const Node& node, const std::string& id) -> int
{
    const auto found = std::ranges::find(node.rows, id, &Row::id);
    return found == node.rows.end() ? -1 : static_cast<int>(found - node.rows.begin());
}

auto IsUnderFace(const Node& node, const Row& row) -> bool
{
    return row.top >= node.faceTall;
}

} // namespace

TEST_CASE("3D graph: a block is as big as its picture, whatever its rows", "[graphview]")
{
    const float shape = GENERATE(9.0f / 16.0f, 1.0f, 16.0f / 9.0f, 4.0f);
    const int settings = GENERATE(0, 2, 30);
    CAPTURE(shape, settings);
    Graph graph = MakePictured(shape, settings);
    const Node& node = NodeOf(graph);
    const Rect face = FaceOf(node);

    CHECK(node.half.y * 2.0f == Approx(node.faceTall)); // nothing hangs under it
    const bool isTooWideForWords = shape == 4.0f;
    CHECK((face.right - face.left) / (face.top - face.bottom) ==
          Approx(shape).margin(isTooWideForWords ? 1.0 : 0.001));
    CheckFace(graph, node);
    CheckPins(graph.levels[0], 0);
}

TEST_CASE("3D graph: what doesn't fit on a picture waits behind '+ 9 more'", "[graphview]")
{
    Graph graph = MakePictured(16.0f / 9.0f, 10);
    Node& node = NodeOf(graph);
    const int more = RowCalled(node, kMoreRow);
    REQUIRE(more >= 0);

    // The first ones show, and headings never do.
    const auto shown = std::ranges::count(node.rows, false, &Row::isHidden) - 1;
    CHECK(shown >= 4);
    for (std::size_t row = 0; row + 1 < node.rows.size(); ++row)
        CHECK(node.rows[row].isHidden == (row >= static_cast<std::size_t>(shown)));
    CHECK(node.rows[static_cast<std::size_t>(more)].name ==
          std::to_string(12 - static_cast<int>(shown)) + " more");

    // Opened, all hang under the picture, and nothing on it moves.
    const std::vector<Row> before = node.rows;
    const float faceTall = node.faceTall;
    node.showsMore = true;
    LayOutRows(node);
    CHECK(node.faceTall == faceTall);
    CHECK(node.half.y * 2.0f > faceTall);
    CheckFace(graph, node);
    CheckPins(graph.levels[0], 0);
    for (std::size_t row = 0; row < node.rows.size(); ++row)
    {
        CHECK_FALSE(node.rows[row].isHidden);
        CHECK(IsUnderFace(node, node.rows[row]) == before[row].isHidden);
        CHECK((before[row].isHidden || node.rows[row].top == before[row].top));
    }
}

TEST_CASE("3D graph: a wired setting always shows, and an input always has its pin", "[graphview]")
{
    const float shape = GENERATE(16.0f / 9.0f, 4.0f);
    CAPTURE(shape);
    const std::vector<int> wired{3, 12, 13, 14, 15, 16, 17};
    Graph graph = MakePictured(shape, 20, wired);
    const Node& node = NodeOf(graph);
    for (const int setting : wired)
        CHECK_FALSE(node.rows[static_cast<std::size_t>(setting) + 1].isHidden);
    CHECK(node.half.y * 2.0f > node.faceTall); // they can't all be on it
    CheckFace(graph, node);
    CheckPins(graph.levels[0], 0);

    const std::vector<Pin> pins = PinsOf(graph.levels[0], 0);
    CHECK(std::ranges::find(pins, Pin{0, 0, true}) != pins.end());
    CHECK(std::ranges::find(pins, Pin{0, 2, true}) == pins.end()); // hidden with its setting
}

TEST_CASE("3D graph: what's hidden can't be pressed", "[graphview]")
{
    Graph graph = MakePictured(16.0f / 9.0f, 10);
    const Node& node = NodeOf(graph);
    const int more = RowCalled(node, kMoreRow);
    for (float y = -node.half.y; y < node.half.y; y += 1.0f)
    {
        for (const float x : {-80.0f, 0.0f, 80.0f})
        {
            const SliderPlace slider = SliderUnder(node, {x, y, node.half.z});
            CHECK((slider.row < 0 || !node.rows[static_cast<std::size_t>(slider.row)].isHidden));
            const int heading = HeadingUnder(node, {x, y, node.half.z});
            CHECK((heading < 0 || heading == more));
        }
    }
}

TEST_CASE("3D graph: what's under a heading stays with it, also if there's room", "[graphview]")
{
    Graph graph = MakePictured(16.0f / 9.0f, 1);
    Node& node = NodeOf(graph);
    graph.settings.push_back({.value = 0.5f, .number = "0.50"});
    node.rows.insert(node.rows.end() - 1, // before "1 more", as a node's own rows are read
                     Row{.name = "Red", .setting = 1, .input = Carries::Number, .id = "set:red"});
    LayOutRows(node);
    REQUIRE(RowCalled(node, "fold:Colours") < RowCalled(node, "set:red"));

    const auto isHidden = [&](const std::string& id) {
        return node.rows[static_cast<std::size_t>(RowCalled(node, id))].isHidden;
    };
    CHECK_FALSE(isHidden("set:0"));
    CHECK(isHidden("fold:Colours"));
    CHECK(isHidden("set:red"));

    node.showsMore = true;
    LayOutRows(node);
    CHECK_FALSE(isHidden("set:red"));
    CHECK(IsUnderFace(node, node.rows[static_cast<std::size_t>(RowCalled(node, "set:red"))]));
}

TEST_CASE("3D graph: a press on the start of '+ 9 more' opens it, with pins beside it",
          "[graphview]")
{
    Desk desk;
    desk.graph = MakePictured(16.0f / 9.0f, 0);
    Node& node = NodeOf(desk.graph);
    for (int port = 0; port < 12; ++port)
        node.rows.push_back(
            {.name = "Object", .input = Carries::Picture, .id = "port:" + std::to_string(port)});
    LayOutRows(node);
    Look further = LookAtLevel(desk.graph, desk.view, 0);
    further.distance *= GENERATE(1.0f, 2.0f, 3.0f, 4.0f);
    desk.view.Jump(further);

    const int more = RowCalled(node, kMoreRow);
    const Row& row = node.rows[static_cast<std::size_t>(more)];
    const float middle = RowTop(node, more) - kWordsTall * 0.5f;
    const Pointer start = desk.Seen(0, {row.left + 1.0f, middle, node.half.z});
    CHECK_FALSE(desk.hands.PinToTake(start));
    desk.hands.PressLeft(start, 1);
    CHECK_FALSE(desk.hands.WireHeld());
}

TEST_CASE("3D graph: a display fills its block as a picture does", "[graphview]")
{
    Graph graph = MakePictured(16.0f / 9.0f, 30);
    Node& node = NodeOf(graph);
    const float pictured = node.faceTall;
    node.screen = Screen::Scope;
    LayOutRows(node);
    CHECK(node.faceTall == Approx(pictured));
    CHECK(RowCalled(node, kMoreRow) >= 0);
}

TEST_CASE("3D graph: a node without a picture has all its rows on it", "[graphview]")
{
    Graph graph = MakePictured(16.0f / 9.0f, 30);
    Node& node = NodeOf(graph);
    node.screen = GENERATE(Screen::None, Screen::Scope);
    node.screenShape = 0.0f; // a screen with no shape of its own
    LayOutRows(node);
    CHECK(RowCalled(node, kMoreRow) < 0);
    CHECK(node.faceTall == Approx(node.half.y * 2.0f));
    CHECK(std::ranges::none_of(node.rows, &Row::isHidden));
    CheckFace(graph, node);
}

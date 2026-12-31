// A colour's row on a node of the 3D graph (graphview/Face.hpp, LayOutRows.cpp): its name and
// swatch, where a click opens it, and what it opens to on a picture that's full.

#include "graphview/checks.hpp"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cstddef>
#include <string>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

constexpr const char* kColour = "fold:Colour";

/// A picture with this many settings, and after them a colour and one more setting. An open colour
/// has its three parts under it, and a closed one green, if that `isGreenWired`.
auto MakePictured(int settings, bool isOpen, bool isGreenWired = false) -> Graph
{
    Graph graph;
    Node node{.title = "Clouds",
              .half = {HalfWidthFor(16.0f / 9.0f, kHalfWidth), 60.0f, kHalfThickness},
              .screen = Screen::Picture,
              .screenShape = 16.0f / 9.0f};
    const auto addSetting = [&](std::string id, bool isPart, bool isWired) {
        node.rows.push_back({.name = "Setting",
                             .setting = static_cast<int>(graph.settings.size()),
                             .input = Carries::Number,
                             .isWired = isWired,
                             .id = std::move(id),
                             .isPartOfColour = isPart});
        graph.settings.push_back({.value = 0.5f, .number = "0.50"});
    };

    for (int i = 0; i < settings; ++i)
        addSetting("set:" + std::to_string(i), false, false);
    node.rows.push_back({.name = "Colour",
                         .kind = Row::Kind::Colour,
                         .id = kColour,
                         .isOn = isOpen,
                         .controlHeight = 20.0f});
    for (const char* part : {"set:red", "set:green", "set:blue"})
    {
        const bool isWired = isGreenWired && part == std::string("set:green");
        if (isOpen || isWired)
            addSetting(part, true, isWired);
    }
    addSetting("set:last", false, false);
    LayOutRows(node);
    graph.levels = {{.nodes = {node}}};
    return graph;
}

auto NodeOf(Graph& graph) -> Node&
{
    return graph.levels[0].nodes[0];
}

auto PlaceOf(const Node& node, const std::string& id) -> int
{
    const auto found = std::ranges::find(node.rows, id, &Row::id);
    INFO(id);
    REQUIRE(found != node.rows.end());
    return static_cast<int>(found - node.rows.begin());
}

auto RowOf(const Node& node, const std::string& id) -> const Row&
{
    return node.rows[static_cast<std::size_t>(PlaceOf(node, id))];
}

} // namespace

TEST_CASE("3D graph: a colour is one row, its name level with its swatch", "[graphview]")
{
    const float controlHeight = GENERATE(0.0f, 20.0f); // too far away for its control, and near
    Graph graph = MakePictured(1, false);
    Node& node = NodeOf(graph);
    const int row = PlaceOf(node, kColour);
    node.rows[static_cast<std::size_t>(row)].controlHeight = controlHeight;
    LayOutRows(node);
    CheckFace(graph, node);

    const Rect swatch = SwatchOf(node, row);
    const std::vector<FaceWords> words = WordsOn(graph, node);
    const auto name = std::ranges::find(words, "+ Colour", &FaceWords::text);
    REQUIRE(name != words.end());
    const Rect cover = CoverOf(*name);
    CHECK(swatch.right == Approx(node.half.x - kFaceMargin));
    CHECK(swatch.right - swatch.left >= 40.0f);
    CHECK(cover.right < swatch.left);
    CHECK((cover.bottom + cover.top) * 0.5f ==
          Approx((swatch.bottom + swatch.top) * 0.5f).margin(0.5));

    // The app's own control is only on the swatch, and the name stays.
    if (controlHeight > 0.0f)
        CHECK(ControlBoxOf(node, row) == swatch);
    node.rows[static_cast<std::size_t>(row)].isControlDrawn = true;
    CHECK(WordsOn(graph, node).size() == words.size());
}

TEST_CASE("3D graph: a click anywhere on a colour's row opens it, and only there", "[graphview]")
{
    Graph graph = MakePictured(1, false);
    const Node& node = NodeOf(graph);
    const int row = PlaceOf(node, kColour);
    const Rect swatch = SwatchOf(node, row);
    const auto under = [&](float x, float y) { return HeadingUnder(node, {x, y, node.half.z}); };

    for (const float x : {-node.half.x + kFaceMargin + 1.0f, (swatch.left + swatch.right) * 0.5f})
    {
        CHECK(under(x, swatch.top - 1.0f) == row);
        CHECK(under(x, swatch.bottom + 1.0f) == row);
        CHECK(under(x, swatch.top + kControlTop + 1.0f) == -1);
        CHECK(under(x, swatch.bottom - kControlTop - 1.0f) == -1);
    }

    // What a press on the name takes is framed: not the swatch, which is for the picker.
    const Rect frame = FrameOf(node, row, false);
    CHECK(frame.right < swatch.left);
    CHECK(frame.left < -node.half.x + kFaceMargin);
}

TEST_CASE("3D graph: a closed colour counts as one for '+ N more'", "[graphview]")
{
    Graph graph = MakePictured(10, false);
    Graph open = MakePictured(10, true); // it's hidden itself, and its parts with it
    for (Graph* each : {&graph, &open})
    {
        const Node& node = NodeOf(*each);
        const auto shown = std::ranges::count_if(
            node.rows, [](const Row& row) { return !row.isHidden && row.setting >= 0; });
        CHECK(RowOf(node, kColour).isHidden);
        CHECK(RowOf(node, kMoreRow).name == std::to_string(12 - shown) + " more");
        CHECK(node.half.y * 2.0f == Approx(node.faceTall)); // nothing hangs under it
        CheckFace(*each, node);
    }
}

TEST_CASE("3D graph: what a colour opens to shows, also on a picture that's full", "[graphview]")
{
    Graph closed = MakePictured(2, false);
    REQUIRE_FALSE(RowOf(NodeOf(closed), kColour).isHidden);

    Graph graph = MakePictured(2, true);
    Node& node = NodeOf(graph);
    for (const char* part : {"set:red", "set:green", "set:blue"})
        CHECK_FALSE(RowOf(node, part).isHidden);
    CHECK(RowOf(node, "set:blue").top >= node.faceTall); // under the picture
    CHECK(RowOf(node, "set:last").isHidden);
    CHECK(RowOf(node, kMoreRow).name == "1 more");
    CheckFace(graph, node);

    // With the rest open too, it all hangs there in its own order.
    node.showsMore = true;
    LayOutRows(node);
    CHECK(RowOf(node, "set:last").top > RowOf(node, "set:blue").top);
    CHECK(RowOf(node, kMoreRow).name == "1 more");
    CheckFace(graph, node);
}

TEST_CASE("3D graph: a colour's wired part shows, though the colour itself doesn't", "[graphview]")
{
    Graph graph = MakePictured(10, false, true);
    Node& node = NodeOf(graph);
    CHECK(RowOf(node, kColour).isHidden);
    CHECK_FALSE(RowOf(node, "set:green").isHidden);

    // With the sliders hidden both are, and the wire keeps its pin.
    node.hidesSliders = true;
    LayOutRows(node);
    CHECK(RowOf(node, kColour).isHidden);
    CHECK(RowOf(node, "set:green").isHidden);
    const std::vector<Pin> pins = PinsOf(graph.levels[0], 0);
    CHECK(std::ranges::find(pins, Pin{0, PlaceOf(node, "set:green"), true}) != pins.end());
}

// What's on a node of the 3D graph, and where (graphview/Face.hpp, FaceWords.hpp): every kind of
// row, collapsed nodes, and words too long for their place.

#include "graphview/Words.hpp"
#include "graphview/checks.hpp"

#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <string>
#include <utility>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

/// Every kind of row on one node, all of them called `name` and with `value` beside it.
auto MakeEveryRow(const std::string& name, const std::string& value) -> Graph
{
    using enum Carries;
    Graph graph{.settings = {{.value = 0.5f, .number = value}, {.number = value}}};
    std::vector<Row> rows{
        {.name = name, .output = Number},
        {.name = name, .input = Picture, .isWired = true},
        {.name = name, .setting = 0},
        {.name = name, .setting = 1, .input = Number, .hasAmount = true, .isWired = true},
        {.name = name, .input = Number, .value = value},
        {.name = name, .kind = Row::Kind::Checkbox, .isOn = true},
        {.name = name, .kind = Row::Kind::Heading, .value = value},
        {.name = name, .kind = Row::Kind::Colour},
        {.name = name, .kind = Row::Kind::Colour, .controlHeight = 20.0f},
        {.kind = Row::Kind::Note, .lines = {"One line", "and another"}},
        {.kind = Row::Kind::Warning, .lines = {"File not found."}},
        {.setting = 0},
        {.value = value, .isBesideLast = true},
        {.name = name, .output = Number, .isWired = true},
    };
    Node node{.title = name, .screen = Screen::Scope, .rows = std::move(rows), .output = Picture};
    LayOutRows(node);
    graph.levels = {{.nodes = {node}}};
    return graph;
}

} // namespace

TEST_CASE("3D graph: every kind of row has its own place on its node", "[graphview]")
{
    const Graph graph = MakeEveryRow("Name", "1.00 s");
    const Node& node = graph.levels[0].nodes[0];
    CheckFace(graph, node);
    CheckPins(graph.levels[0], 0);

    // Under each other, but for the one beside the last.
    for (std::size_t row = 1; row < node.rows.size(); ++row)
    {
        const bool isBeside = node.rows[row].isBesideLast;
        CHECK((node.rows[row].top > node.rows[row - 1].top) == !isBeside);
        CHECK((node.rows[row].left > node.rows[row - 1].right) == isBeside);
    }
}

TEST_CASE("3D graph: a node's top stays where it is when its rows change", "[graphview]")
{
    Node node = MakeEveryRow("Name", "1").levels[0].nodes[0];
    const float top = node.centre.y + node.half.y;
    const float tall = node.half.y;
    node.rows.resize(2);
    LayOutRows(node);
    CHECK(node.half.y < tall);
    CHECK(node.centre.y + node.half.y == Approx(top));
}

TEST_CASE("3D graph: a collapsed node shows its title and the pins with a wire", "[graphview]")
{
    Graph graph = MakeEveryRow("Name", "1.00 s");
    Node& node = graph.levels[0].nodes[0];
    const float tall = node.half.y;
    node.isCollapsed = true;
    LayOutRows(node);
    CheckFace(graph, node);
    CheckPins(graph.levels[0], 0);
    CHECK(node.half.y < tall * 0.5f);
    CHECK(PinsOf(graph.levels[0], 0).size() == 4); // its own output, and three with a wire
    CHECK(WordsOn(graph, node).size() == 2);
    CHECK(SliderUnder(node, {0.0f, 0.0f, node.half.z}).row == -1);
}

TEST_CASE("3D graph: a slider on powers of ten has its knob where today's is", "[graphview]")
{
    const Setting plain{.low = 0.0f, .high = 10.0f};
    CHECK(ShareOf(plain, 5.0f) == Approx(0.5f));
    CHECK(ShareOf(plain, 50.0f) == 1.0f); // never off its groove

    const Setting powers{.low = 0.0f, .high = 100.0f, .smallest = 0.01f};
    CHECK(ShareOf(powers, 0.0f) == 0.0f);
    CHECK(ShareOf(powers, 1.0f) == Approx(0.5f));
    CHECK(ShareOf(powers, 100.0f) == Approx(1.0f));

    const Setting mirrored{.low = -100.0f, .high = 100.0f, .smallest = 0.01f};
    CHECK(ShareOf(mirrored, 0.0f) == Approx(0.5f));
    CHECK(ShareOf(mirrored, 1.0f) == Approx(0.75f));
    CHECK(ShareOf(mirrored, -1.0f) == Approx(0.25f));

    CHECK(ShareOf({.low = 1.0f, .high = 1.0f}, 1.0f) == 0.0f);
}

TEST_CASE("3D graph: long names and values are cut short", "[graphview]")
{
    const Graph graph = MakeEveryRow(std::string(200, 'w'), std::string(200, 'v'));
    CheckFace(graph, graph.levels[0].nodes[0]);
    CHECK(TitleOn(graph.levels[0].nodes[0]).text.ends_with("..."));
    CHECK(CutToFit("Contrast", 10.0f, 48.0f) == "Contrast");
    CHECK(CutToFit("Brightness", 10.0f, 48.0f) == "Brigh...");
}

TEST_CASE("3D graph: a long title is written smaller before it's cut short", "[graphview]")
{
    Node node{.title = "Noise"};
    CHECK(TitleOn(node).size == kTitleSize);
    node.title = "Gradient noise, spinning";
    CHECK(TitleOn(node).text == node.title);
    CHECK(TitleOn(node).size == 14.0f);
    node.title = std::string(40, 'w');
    CHECK(TitleOn(node).text.ends_with("..."));
    CHECK(TitleOn(node).size == kSmallestTitle);
}

TEST_CASE("3D graph: notes are broken into lines between words", "[graphview]")
{
    using Lines = std::vector<std::string>;
    CHECK(BreakIntoLines("one two three", 10.0f, 48.0f, 4) == Lines{"one two", "three"});
    CHECK(BreakIntoLines("one\ntwo", 10.0f, 48.0f, 4) == Lines{"one", "two"});
    CHECK(BreakIntoLines("onetwothree", 10.0f, 48.0f, 4) == Lines{"onetwoth", "ree"});
    CHECK(BreakIntoLines("one two three", 10.0f, 48.0f, 1) == Lines{"one t..."});
    CHECK(BreakIntoLines("", 10.0f, 48.0f, 4).empty());
}

TEST_CASE("3D graph: letters the font lacks have others in their place", "[graphview]")
{
    CHECK(PlainLetters("45° → é") == "45 deg -> ?");
}

TEST_CASE("3D graph: a slider is one shape, a line that thickens up to its value", "[graphview]")
{
    Graph graph = MakeEveryRow("Name", "1.00 s");
    Setting& setting = graph.settings[0];
    constexpr int kSlider = 2;
    setting.value = GENERATE(0.0f, 0.4f, 1.0f);
    const Node& node = graph.levels[0].nodes[0];
    const SliderShape slider = SliderShapeOf(graph, node, kSlider);
    const Rect groove = GrooveOf(node, kSlider);

    CHECK(slider.filled.left == slider.line.left);
    CHECK(slider.filled.bottom == slider.line.bottom); // they share their foot
    CHECK(slider.line.right == groove.right);
    CHECK(slider.line.top - slider.line.bottom == Approx(kDot));
    CHECK(slider.filled.top == groove.top);
    const float least = groove.left + 2.0f * kDot;
    const float value = Mix(groove.left, groove.right, setting.value);
    CHECK(slider.filled.right == Approx(std::max(value, least)));
    CHECK_FALSE(slider.now);

    // With a wire in, a mark goes along it, within the ends.
    setting.isMoved = true;
    setting.amount = 0.4f;
    setting.now = 1.0f;
    const SliderShape moved = SliderShapeOf(graph, node, kSlider);
    REQUIRE(moved.now);
    CHECK(moved.now->right <= groove.right + 0.001f);
    REQUIRE(moved.reach);
    CHECK(moved.reach->right - moved.reach->left <= 0.4f * (groove.right - groove.left) + 0.01f);
}

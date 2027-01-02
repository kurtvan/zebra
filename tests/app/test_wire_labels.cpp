// What the labels on wires in the 3D graph say, how big they are, and where they go
// (app/WireLabels.hpp).

#include "app/WireLabels.hpp"
#include "graphview/Fronts.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_all.hpp>

#include <limits>

using namespace gv;
using namespace gv::app;
using graphview::Carries;
using graphview::Rect;

namespace {

using Places = std::vector<std::optional<Rect>>;

/// LFO's Value into Blur's Radius, but carrying this.
auto OneWire(Carries carries) -> graphview::Level
{
    graphview::Level level;
    level.nodes = {{.title = "LFO", .output = carries, .outputName = "Value"},
                   {.title = "Blur", .rows = {{.name = "Radius", .input = carries}}}};
    level.wires = {{.from = 0, .to = 1, .toRow = 0}};
    return level;
}

auto Describe(Carries carries, const WireContents& contents = {}) -> WireLabel
{
    const graphview::Level level = OneWire(carries);
    return DescribeWire(level, level.wires.front(), contents);
}

constexpr float kPaneWide = 1000.f;
constexpr float kPaneTall = 700.f;

auto Pane(std::vector<Rect> nodes = {}) -> LabelSurroundings
{
    return {.nodes = std::move(nodes), .paneWidth = kPaneWide, .paneHeight = kPaneTall};
}

/// A level wire at this height.
auto Across(float from, float to, float y) -> LabelToPlace
{
    return {.way = {{{from, y, 0.f}, {to, y, 0.f}}}, .size = {150.f, 60.f}};
}

auto IsInPane(const Rect& box) -> bool
{
    return box.left >= 0.f && box.bottom >= 0.f && box.right <= kPaneWide && box.top <= kPaneTall;
}

} // namespace

TEST_CASE("Wire labels: the words for each kind of wire", "[graph3d][label]")
{
    const std::vector<std::string> ends{"from LFO: Value", "to Blur: Radius"};
    const auto with = [&](std::vector<std::string> first) {
        first.insert(first.end(), ends.begin(), ends.end());
        return first;
    };

    CHECK(Describe(Carries::Picture).lines == with({"Picture"}));
    CHECK(Describe(Carries::Audio, {.level = 0.5f}).lines == with({"Audio"}));
    CHECK(Describe(Carries::Object).lines == with({"3D object"}));
    CHECK(Describe(Carries::Field).lines == with({"Field", "a number at every point"}));
    CHECK(Describe(Carries::Number, {.number = 0.417f}).lines == with({"Number 0.42"}));
}

TEST_CASE("Wire labels: what isn't known isn't said", "[graph3d][label]")
{
    constexpr float kNone = std::numeric_limits<float>::quiet_NaN();
    CHECK(Describe(Carries::Number).lines.front() == "Number");
    CHECK(Describe(Carries::Number, {.number = kNone}).lines.front() == "Number");

    for (const Carries kind :
         {Carries::Picture, Carries::Number, Carries::Audio, Carries::Object, Carries::Field})
        CHECK(Describe(kind).drawing == LabelDrawing::None);
    CHECK(Describe(Carries::Number, {.recent = {0.1f}}).drawing == LabelDrawing::Line);
    CHECK(Describe(Carries::Audio, {.level = 0.f}).drawing == LabelDrawing::Meter);
    CHECK(Describe(Carries::Picture, {.picture = "a"}).drawing == LabelDrawing::Picture);
}

TEST_CASE("Wire labels: long names are cut, and a number doesn't change the size",
          "[graph3d][label]")
{
    graphview::Level level = OneWire(Carries::Number);
    level.nodes[0].outputName.clear();
    CHECK(DescribeWire(level, level.wires.front(), {}).lines[1] == "from LFO");

    level.nodes[0].title = "A name that goes on and on and on and on";
    const WireLabel label = DescribeWire(level, level.wires.front(), {});
    CHECK(label.lines[1].size() == 30);
    CHECK(label.lines[1].ends_with("..."));

    const LabelSize size = SizeOf(Describe(Carries::Number, {.number = 0.f}));
    CHECK(size.wide == SizeOf(Describe(Carries::Number, {.number = -123.45f})).wide);
    CHECK(size.tall < SizeOf(Describe(Carries::Number, {.recent = {1.f}})).tall);
}

TEST_CASE("Wire labels: one goes by the middle of its wire, off the nodes", "[graph3d][label]")
{
    const Places free = PlaceLabels({Across(200.f, 800.f, 300.f)}, Pane());
    REQUIRE(free.front());
    CHECK((free.front()->left + free.front()->right) * 0.5f == 500.f);
    CHECK(free.front()->bottom > 300.f);
    CHECK(free.front()->bottom < 310.f);

    const LabelToPlace upright{.way = {{{500.f, 100.f, 0.f}, {500.f, 600.f, 0.f}}},
                               .size = {150.f, 60.f}};
    const Places aside = PlaceLabels({upright}, Pane());
    REQUIRE(aside.front());
    CHECK(aside.front()->left == 508.f); // not over its own wire
    CHECK((aside.front()->bottom + aside.front()->top) * 0.5f == 350.f);

    const Rect node{420.f, 200.f, 580.f, 420.f};
    const Places beside = PlaceLabels({Across(200.f, 800.f, 300.f)}, Pane({node}));
    REQUIRE(beside.front());
    CHECK_FALSE(Overlap(*beside.front(), node));
}

TEST_CASE("Wire labels: one is always in the pane, if its wire can be seen", "[graph3d][label]")
{
    const float y = GENERATE(1.f, 350.f, 699.f);
    const float from = GENERATE(-5000.f, 3.f, 980.f);
    const Places places = PlaceLabels({Across(from, from + 5900.f, y)}, Pane());
    REQUIRE(places.front());
    CHECK(IsInPane(*places.front()));

    CHECK_FALSE(PlaceLabels({Across(1200.f, 1500.f, y)}, Pane()).front());
    CHECK_FALSE(PlaceLabels({LabelToPlace{}}, Pane()).front());

    // With nodes all over it, it still shows, off the signs.
    LabelSurroundings crowded = Pane({{0.f, 0.f, kPaneWide, kPaneTall}});
    crowded.signs = {{0.f, 0.f, kPaneWide, 200.f}};
    const Places over = PlaceLabels({Across(100.f, 900.f, 190.f)}, crowded);
    REQUIRE(over.front());
    CHECK(over.front()->bottom >= 200.f);
}

TEST_CASE("Wire labels: several show if they fit, and else the last one clicked",
          "[graph3d][label]")
{
    const LabelToPlace first = Across(200.f, 800.f, 200.f);
    const LabelToPlace second = Across(200.f, 800.f, 500.f);
    const Places both = PlaceLabels({first, second}, Pane());
    REQUIRE((both[0] && both[1]));
    CHECK_FALSE(Overlap(*both[0], *both[1]));

    const Rect everywhere{0.f, 0.f, kPaneWide, 400.f}; // no room by the first
    const Places last = PlaceLabels({first, second}, Pane({everywhere}));
    CHECK_FALSE(last[0]);
    CHECK(last[1]);
    const Places other = PlaceLabels({second, first}, Pane({everywhere}));
    CHECK_FALSE(other[0]);
    CHECK(other[1]);

    // One that's out of sight takes nothing from the others.
    const Places seen = PlaceLabels({first, Across(1200.f, 1500.f, 300.f)}, Pane());
    CHECK(seen[0]);
    CHECK_FALSE(seen[1]);
}

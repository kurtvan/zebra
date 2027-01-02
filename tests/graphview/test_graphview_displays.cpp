// The 3D graph's displays (src/graphview/): that each says what its node's settings are, and that
// they're made of whole big pixels.

#include "graphview/Displays.hpp"
#include "graphview/Dots.hpp"
#include "graphview/Wiring.hpp"
#include "graphview/desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

constexpr int kSunLevel = 2;
constexpr int kSunNode = 2; // on Landscape's level
constexpr int kSoundNode = 0;
constexpr ScreenShown kLfoShown{Screen::Lfo, kSunLevel, kLfoNode};
constexpr ScreenShown kLightShown{Screen::Light, kSunLevel, kLightNode};
constexpr ScreenShown kBandShown{Screen::Band, 0, kBandNode};
constexpr ScreenShown kSoundShown{Screen::Scope, 0, kSoundNode};
constexpr BigPixelsAcross kSmallPaper{kWindowWide * 0.5f, kWindowTall * 0.5f};

/// The graph with no wires, so settings are where their sliders are.
auto UnwiredGraph() -> Graph
{
    Graph graph = MakeLandscapeGraph();
    for (Level& level : graph.levels)
    {
        level.wires.clear();
        FitToWires(level);
    }
    return graph;
}

/// Has a display plot these heights, the newest last.
void Record(Graph& graph, const ScreenShown& shown, std::vector<float> samples)
{
    graph.levels[static_cast<std::size_t>(shown.level)]
        .nodes[static_cast<std::size_t>(shown.node)]
        .samples = std::move(samples);
}

auto Steady(float height) -> std::vector<float>
{
    return std::vector<float>(kSamplesAcross, height);
}

/// The lowest and highest black dot in a column, or -1 and -1.
auto InkIn(const Dots& dots, int x) -> std::pair<int, int>
{
    std::pair<int, int> ink{-1, -1};
    for (int y = 0; y < dots.Tall(); ++y)
        if (dots.IsBlack(x, y))
            ink = {ink.first < 0 ? y : ink.first, y};
    return ink;
}

/// Slides a setting to a share of its range, as if by hand, at `seconds`.
void Set(Graph& graph, SettingPlace place, float share, double seconds = 1.0)
{
    Setting& setting = graph.settings[place];
    setting.value = Mix(setting.low, setting.high, share);
    MoveSettings(graph, seconds);
}

/// A display on dots, as they'd be on a node that's straight on.
auto DotsOf(const Graph& graph, const ScreenShown& shown, int wide = 74, int tall = 38) -> Dots
{
    const DotsPlace place{
        .wide = wide,
        .tall = tall,
        .canvas = {.wide = static_cast<float>(wide), .tall = static_cast<float>(tall)}};
    std::vector<Mark> marks;
    DrawDisplay(graph, shown, place.canvas, marks);
    Dots dots{place};
    for (const Mark& mark : marks)
        dots.Paint(mark);
    return dots;
}

auto PlaceOn(const Desk& desk, int node) -> DotsPlace
{
    const Node& shown = desk.graph.levels[static_cast<std::size_t>(desk.hands.LevelHere())]
                            .nodes[static_cast<std::size_t>(node)];
    const PlacedLevel placed = desk.PlacedHere();
    return PlaceDots(FaceOf(shown), shown.half.z, placed.nodes[static_cast<std::size_t>(node)].body,
                     desk.view, kSmallPaper);
}

/// Where a place on a node's face is on the paper, in big pixels.
auto OnPaper(const Desk& desk, int node, float x, float y) -> Spot
{
    const Pointer seen = desk.Seen(node, {x, y, kHalfThickness});
    return {seen.x / kWindowWide * kSmallPaper.wide, seen.y / kWindowTall * kSmallPaper.tall};
}

} // namespace

TEST_CASE("3D graph: a display's samples are read by how long ago they were", "[graphview]")
{
    const std::vector<float> samples{0.9f, 0.2f, 0.5f, 0.1f};
    CHECK(PeakAged(samples, 0, 1) == 0.1f);
    CHECK(PeakAged(samples, 1, 2) == 0.5f);
    CHECK(PeakAged(samples, 0, 3) == 0.5f);
    CHECK(PeakAged(samples, 0, 100) == 0.9f);
    CHECK(PeakAged(samples, 2, 2) == 0.2f); // an empty stretch: the one at its start
    CHECK_FALSE(PeakAged(samples, 4, 8).has_value());
    CHECK_FALSE(PeakAged({}, 0, 1).has_value());
}

TEST_CASE("3D graph: the band's bars are the loudest of each stretch, the newest on the right",
          "[graphview]")
{
    std::vector<float> samples(BandFigure::kSamplesPerBar * 3, 0.25f);
    samples.back() = 0.75f;
    samples.front() = 0.5f;

    const BandFigure band = BandFigureOf(samples);
    CHECK(band.bars[7] == 0.75f);
    CHECK(band.bars[6] == 0.25f);
    CHECK(band.bars[5] == 0.5f);
    for (int bar = 0; bar < 5; ++bar)
        CHECK_FALSE(band.bars[static_cast<std::size_t>(bar)].has_value()); // from before
}

TEST_CASE("3D graph: a display with nothing recorded is empty", "[graphview]")
{
    const Graph graph = UnwiredGraph();
    for (const ScreenShown& shown : {kSoundShown, kBandShown, kLfoShown})
    {
        const Dots dots = DotsOf(graph, shown);
        CHECK(std::ranges::count(dots.Bytes(), 255) == 0);
    }
}

TEST_CASE("3D graph: silence is flat, and loudness rises from the foot", "[graphview]")
{
    Graph graph = UnwiredGraph();
    Record(graph, kSoundShown, Steady(0.0f));
    const Dots silent = DotsOf(graph, kSoundShown);
    const std::pair<int, int> flat = InkIn(silent, 0);
    CHECK(flat.first == flat.second);
    for (int x = 0; x < silent.Wide(); ++x)
        CHECK(InkIn(silent, x) == flat);

    Record(graph, kSoundShown, Steady(1.0f));
    const Dots loud = DotsOf(graph, kSoundShown);
    CHECK(InkIn(loud, 40).first == flat.first);
    CHECK(InkIn(loud, 40).second == loud.Tall() - 1 - flat.first);

    Record(graph, kSoundShown, Steady(0.5f));
    const int half = InkIn(DotsOf(graph, kSoundShown), 40).second - flat.first;
    CHECK(half == Approx((loud.Tall() - 2 * flat.first) / 2).margin(1));
}

TEST_CASE("3D graph: what was just recorded is on the right, and nothing is before it began",
          "[graphview]")
{
    Graph graph = UnwiredGraph();
    Record(graph, kSoundShown, std::vector<float>(kSamplesAcross / 2, 1.0f));
    const Dots dots = DotsOf(graph, kSoundShown, 80, 40);
    CHECK(InkIn(dots, 39).first == -1);
    CHECK(InkIn(dots, 40).first >= 0);
    CHECK(InkIn(dots, 79).first >= 0);
}

TEST_CASE("3D graph: the LFO's line ends in a ball at the height its number is now", "[graphview]")
{
    Graph graph = UnwiredGraph();
    const auto ballAt = [&](float height) {
        std::vector<float> samples = Steady(0.5f);
        samples.back() = height;
        Record(graph, kLfoShown, samples);
        const Dots dots = DotsOf(graph, kLfoShown, 80, 40);
        const std::pair<int, int> ink = InkIn(dots, dots.Wide() - 5);
        return static_cast<float>(ink.first + ink.second) * 0.5f;
    };

    CHECK(ballAt(0.0f) < 10.0f);
    CHECK(ballAt(1.0f) > 30.0f);
    CHECK(ballAt(0.5f) == Approx(19.5f).margin(1.0f));

    Record(graph, kLfoShown, Steady(0.0f));
    const Dots still = DotsOf(graph, kLfoShown, 80, 40);
    for (int x = 2; x < 60; ++x)
        CHECK(InkIn(still, x) == InkIn(still, 2));
}

TEST_CASE("3D graph: the app's displays are found by their node's type", "[graphview]")
{
    CHECK(DisplayOfType("lfo") == Screen::Lfo);
    CHECK(DisplayOfType("band") == Screen::Band);
    CHECK(DisplayOfType("audioIn") == Screen::Scope);
    for (const char* type : {"", "contrast", "octaves", "light", "viewport"})
        CHECK(DisplayOfType(type) == Screen::None);
}

TEST_CASE("3D graph: the sun crosses the sky with Turn, and its shadow falls the other way",
          "[graphview]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kSunTurn, 0.0f); // -180: behind the viewer
    CHECK(LightFigureOf(graph, kLightShown).across == Approx(-1.0f));
    CHECK(LightFigureOf(graph, kLightShown).shadowAway > 0.1f);
    CHECK_FALSE(LightFigureOf(graph, kLightShown).isInFront);

    Set(graph, kSunTurn, 0.5f); // 0: ahead
    CHECK(LightFigureOf(graph, kLightShown).across == Approx(0.0f));
    CHECK(LightFigureOf(graph, kLightShown).shadowAcross == Approx(0.0f).margin(1e-5));
    CHECK(LightFigureOf(graph, kLightShown).shadowAway < -0.1f);
    CHECK(LightFigureOf(graph, kLightShown).isInFront);

    Set(graph, kSunTurn, 0.75f); // 90: to the right
    CHECK(LightFigureOf(graph, kLightShown).across == Approx(0.5f));
    CHECK(LightFigureOf(graph, kLightShown).shadowAcross < -0.1f);
    CHECK(LightFigureOf(graph, kLightShown).shadowAway == Approx(0.0f).margin(1e-5));

    Set(graph, kSunTurn, 1.0f);
    CHECK(LightFigureOf(graph, kLightShown).across == Approx(1.0f));
}

TEST_CASE("3D graph: the sun is higher with Tilt, and its shadow shorter", "[graphview]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kSunTilt, 0.0f);
    const LightFigure low = LightFigureOf(graph, kLightShown);
    Set(graph, kSunTilt, 0.5f);
    const LightFigure middle = LightFigureOf(graph, kLightShown);
    Set(graph, kSunTilt, 1.0f);
    const LightFigure high = LightFigureOf(graph, kLightShown);

    CHECK(low.up == Approx(5.0f / 90.0f));
    CHECK(middle.up == Approx(0.5f));
    CHECK(high.up == Approx(85.0f / 90.0f));
    CHECK(low.ShadowLength() > 0.8f);
    CHECK(low.ShadowLength() <= 1.0f);
    CHECK(middle.ShadowLength() == Approx(0.4f)); // one block long: 1 / (1 + 1.5)
    CHECK(high.ShadowLength() < 0.1f);
}

TEST_CASE("3D graph: the sun is drawn where Turn and Tilt put it", "[graphview]")
{
    // The middle of what's black in the sky, in shares of the display.
    const auto sunIn = [](const Graph& graph) {
        const Dots dots = DotsOf(graph, kLightShown);
        Spot sum;
        float count = 0.0f;
        for (int y = 19; y < dots.Tall(); ++y)
            for (int x = 0; x < dots.Wide(); ++x)
            {
                if (!dots.IsBlack(x, y))
                    continue;

                sum = {sum.x + static_cast<float>(x) + 0.5f, sum.y + static_cast<float>(y) + 0.5f};
                count += 1.0f;
            }
        return Spot{sum.x / count / static_cast<float>(dots.Wide()),
                    sum.y / count / static_cast<float>(dots.Tall())};
    };

    Graph graph = UnwiredGraph();
    Set(graph, kSunTilt, 0.5f);
    Set(graph, kSunTurn, 0.25f);
    const Spot left = sunIn(graph);
    Set(graph, kSunTurn, 0.75f);
    const Spot right = sunIn(graph);
    Set(graph, kSunTilt, 1.0f);
    const Spot high = sunIn(graph);

    CHECK(left.x == Approx(0.31f).margin(0.02));
    CHECK(right.x == Approx(0.69f).margin(0.02));
    CHECK(right.y == Approx(left.y));
    CHECK(high.x == Approx(right.x));
    CHECK(high.y > right.y + 0.05f);
}

TEST_CASE("3D graph: a wire moves a display just as it moves the value", "[graphview]")
{
    Graph graph = MakeLandscapeGraph();
    graph.settings[kLfoRate].value = 0.4f;
    graph.settings[kSunTurn].amount = 0.5f;
    std::vector<float> places;
    for (double seconds = 0.1; seconds < 3.0; seconds += 0.1)
    {
        MoveSettings(graph, seconds);
        const float across = LightFigureOf(graph, kLightShown).across;
        CHECK(across == Approx(graph.settings[kSunTurn].now / 180.0f));
        places.push_back(across);
    }
    CHECK(std::ranges::max(places) - std::ranges::min(places) > 0.8f);
}

TEST_CASE("3D graph: a group shows the display of the node inside that it names", "[graphview]")
{
    Graph graph = MakeLandscapeGraph();
    const ScreenShown sun = ScreenShownBy(graph, 1, kSunNode);
    CHECK(sun.screen == Screen::Light);
    CHECK(sun.level == kSunLevel);
    CHECK(sun.node == kLightNode);

    // With none named, the picture it makes.
    CHECK(ScreenShownBy(graph, 0, kLandscapeNode).screen == Screen::Picture);
    graph.levels[1].nodes[kSunNode].showsInside = -1;
    CHECK(ScreenShownBy(graph, 1, kSunNode).screen == Screen::Picture);

    // A group that names a group shows what that one does.
    graph.levels[1].nodes[kSunNode].showsInside = kLfoNode;
    graph.levels[0].nodes[kLandscapeNode].showsInside = kSunNode;
    CHECK(ScreenShownBy(graph, 0, kLandscapeNode).screen == Screen::Lfo);
}

TEST_CASE("3D graph: only drawings are displays", "[graphview]")
{
    for (const Screen screen : {Screen::Scope, Screen::Band, Screen::Lfo, Screen::Light})
        CHECK(IsDisplay(screen));
    for (const Screen screen : {Screen::None, Screen::Picture})
        CHECK_FALSE(IsDisplay(screen));
}

TEST_CASE("3D graph: the sun's display answers its slider in the same frame, and rests with it",
          "[graphview]")
{
    const SettingPlace setting = GENERATE(kSunTurn, kSunTilt);
    Graph graph = UnwiredGraph();
    Set(graph, setting, 0.4f);
    const std::vector<std::uint8_t> before = DotsOf(graph, kLightShown).Bytes();
    Set(graph, setting, 0.55f);
    const std::vector<std::uint8_t> after = DotsOf(graph, kLightShown).Bytes();
    CHECK(before != after);

    MoveSettings(graph, 1.31);
    CHECK(DotsOf(graph, kLightShown).Bytes() == after);
}

TEST_CASE("3D graph: a display drawn again is made anew, in the same memory", "[graphview]")
{
    Graph graph = UnwiredGraph();
    Record(graph, kSoundShown, Steady(0.7f));
    Record(graph, kBandShown, Steady(0.4f));
    const DotsPlace place{.wide = 74, .tall = 38, .canvas = {.wide = 74.0f, .tall = 38.0f}};
    std::vector<Mark> marks;
    Dots dots;
    const auto draw = [&](const ScreenShown& shown) {
        DrawDisplay(graph, shown, place.canvas, marks);
        dots.Start(place);
        for (const Mark& mark : marks)
            dots.Paint(mark);
    };

    draw(kSoundShown); // the one with most marks
    const Mark* const marksAt = marks.data();
    const std::uint8_t* const dotsAt = dots.Bytes().data();
    draw(kBandShown);
    CHECK(marks.data() == marksAt);
    CHECK(dots.Bytes().data() == dotsAt);
    CHECK(dots.Bytes() == DotsOf(graph, kBandShown).Bytes());
}

TEST_CASE("3D graph: a display's dots are each one big pixel, wherever its node is", "[graphview]")
{
    const int level = GENERATE(0, 1, 2);
    const int node = level == 0 ? kBandNode : (level == 1 ? kSunNode : kLightNode);
    const float zoom = GENERATE(1.0f, 1.13f, 0.77f);
    Desk desk(level);
    desk.view.Zoom(zoom, 0.0f, 0.0f);
    const DotsPlace first = PlaceOn(desk, node);
    const auto isWhole = [](float place) { return std::abs(place - std::round(place)) < 0.01f; };

    for (int moved = 0; moved < 40; ++moved)
    {
        const DotsPlace place = PlaceOn(desk, node);
        const Spot low = OnPaper(desk, node, place.face.left, place.face.bottom);
        const Spot high = OnPaper(desk, node, place.face.right, place.face.top);
        CAPTURE(level, zoom, moved, low.x, low.y, high.x, high.y);
        CHECK(isWhole(low.x));
        CHECK(isWhole(low.y));
        CHECK(high.x - low.x == Approx(static_cast<float>(place.wide)).margin(0.01));
        CHECK(high.y - low.y == Approx(static_cast<float>(place.tall)).margin(0.01));

        // The same dots every time, so nothing shimmers.
        CHECK(place.wide == first.wide);
        CHECK(place.tall == first.tall);
        CHECK(place.canvas.wide == Approx(static_cast<float>(place.wide)));
        CHECK(place.canvas.tall == Approx(static_cast<float>(place.tall)));
        desk.view.Pan(0.00137f, 0.00091f);
    }
}

TEST_CASE("3D graph: a display on a turned node is the same drawing, narrower", "[graphview]")
{
    Desk desk(kSunLevel);
    const DotsPlace straight = PlaceOn(desk, kLightNode);
    desk.NodeAt(kLightNode).turn = 1.0f;
    const DotsPlace turned = PlaceOn(desk, kLightNode);
    CHECK(static_cast<float>(turned.wide) ==
          Approx(static_cast<float>(straight.wide) * std::cos(1.0f)).margin(0.6));
    CHECK(turned.tall == straight.tall);
    CHECK(turned.canvas.wide == Approx(straight.canvas.wide));

    // A line right across is still right across.
    Dots dots{turned};
    dots.Paint({.a = {0.5f, 5.5f}, .b = {turned.canvas.wide - 0.5f, 5.5f}});
    for (int x = 0; x < dots.Wide(); ++x)
        CHECK(dots.IsBlack(x, 5));

    // And one up its middle is up the middle.
    const float middle = turned.canvas.wide * 0.5f;
    dots.Paint({.a = {middle, 0.5f}, .b = {middle, turned.canvas.tall - 0.5f}});
    CHECK(dots.IsBlack(dots.Wide() / 2, dots.Tall() - 1));
}

TEST_CASE("3D graph: greys are a pattern of black and white dots", "[graphview]")
{
    const DotsPlace place{.wide = 8, .tall = 8, .canvas = {.wide = 8.0f, .tall = 8.0f}};
    const auto blackAt = [&](float ink) {
        Dots dots{place};
        dots.Paint({.kind = Mark::Kind::Box, .b = {8.0f, 8.0f}, .ink = ink});
        CHECK(std::ranges::all_of(dots.Bytes(),
                                  [](std::uint8_t dot) { return dot == 0 || dot == 255; }));
        return std::ranges::count(dots.Bytes(), 255);
    };
    CHECK(blackAt(0.0f) == 0);
    CHECK(blackAt(0.25f) == 16);
    CHECK(blackAt(0.5f) == 32);
    CHECK(blackAt(1.0f) == 64);
}

TEST_CASE("3D graph: alike parts of a display are alike in dots", "[graphview]")
{
    Graph graph = UnwiredGraph();
    Record(graph, kBandShown, Steady(1.0f));
    const int wide = GENERATE(45, 61, 74, 75, 118, 240);
    const Dots dots = DotsOf(graph, kBandShown, wide, wide / 2);

    // Along a row through the bars' feet: the edge, eight bars as wide as each other, the edge.
    const int foot = [&] {
        int y = 0;
        while (!dots.IsBlack(wide / 2, y))
            ++y;
        return y + 2;
    }();
    std::vector<int> bars;
    int run = 0;
    for (int x = 0; x <= wide; ++x)
    {
        if (dots.IsBlack(x, foot))
            ++run;
        else if (run > 0)
            bars.push_back(std::exchange(run, 0));
    }
    CAPTURE(wide, bars);
    REQUIRE(bars.size() == 10);
    CHECK(std::ranges::count(bars, bars[1]) >= 8);
}

// The node prototype's displays (tools/node_prototype): that each says what its node's settings
// are, and that in the Pixels style they're made of whole big pixels.

#include "Displays.hpp"
#include "Dots.hpp"
#include "Wiring.hpp"
#include "node_prototype_desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <utility>
#include <vector>

using namespace gv::prototype;
using Catch::Approx;

namespace {

constexpr int kSunLevel = 2;
constexpr int kSunNode = 2; // on Landscape's level
constexpr ScreenShown kLfoShown{Screen::Lfo, kSunLevel, kLfoNode};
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
    const DotsPlace place{.wide = wide,
                          .tall = tall,
                          .canvas = {.wide = static_cast<float>(wide),
                                     .tall = static_cast<float>(tall),
                                     .isDots = true}};
    Dots dots{place};
    for (const Mark& mark : DrawDisplay(graph, shown, place.canvas))
        dots.Paint(mark);
    return dots;
}

auto PeaksIn(const OctavesFigure& octaves) -> int
{
    constexpr int kPlaces = 400;
    const auto heightAt = [&](int i) {
        return octaves.HeightAt(static_cast<float>(i) / static_cast<float>(kPlaces));
    };
    int peaks = 0;
    for (int i = 1; i < kPlaces; ++i)
        peaks += heightAt(i) > heightAt(i - 1) && heightAt(i) >= heightAt(i + 1) ? 1 : 0;
    return peaks;
}

auto PlaceOn(const Desk& desk, int node) -> DotsPlace
{
    const Node& shown = desk.graph.levels[static_cast<std::size_t>(desk.hands.LevelHere())]
                            .nodes[static_cast<std::size_t>(node)];
    const PlacedLevel placed = desk.PlacedHere();
    return PlaceDots(ScreenOf(shown), shown.half.z,
                     placed.nodes[static_cast<std::size_t>(node)].body, desk.view, kSmallPaper);
}

/// Where a place on a node's face is on the paper, in big pixels.
auto OnPaper(const Desk& desk, int node, float x, float y) -> Spot
{
    const Pointer seen = desk.Seen(node, {x, y, kHalfThickness});
    return {seen.x / kWindowWide * kSmallPaper.wide, seen.y / kWindowTall * kSmallPaper.tall};
}

} // namespace

TEST_CASE("Node prototype: the LFO's wave is squeezed by its rate, with the ball on it now",
          "[prototype]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kLfoRate, 0.0f);
    CHECK(LfoFigureOf(graph, kLfoShown).waves == Approx(0.0f));
    Set(graph, kLfoRate, 0.5f);
    CHECK(LfoFigureOf(graph, kLfoShown).waves == Approx(6.0f));
    Set(graph, kLfoRate, 1.0f);
    CHECK(LfoFigureOf(graph, kLfoShown).waves == Approx(12.0f));

    for (const double seconds : {1.1, 1.25, 1.4})
    {
        MoveSettings(graph, seconds);
        const float ball = LfoFigureOf(graph, kLfoShown).HeightAt(0.5f);
        CHECK(ball * 0.5f + 0.5f == Approx(LfoNow(graph)).margin(1e-4));
    }
}

TEST_CASE("Node prototype: the LFO's wave is as tall as the largest amount it's wired into",
          "[prototype]")
{
    Graph graph = MakeLandscapeGraph();
    Level& level = graph.levels[kSunLevel];
    const auto tall = [&] { return LfoFigureOf(graph, kLfoShown).tall; };

    graph.settings[kSunTurn].amount = 0.5f;
    const float half = tall();
    graph.settings[kSunTurn].amount = 1.0f;
    CHECK(tall() == Approx(1.0f));
    CHECK(half > 0.5f);
    CHECK(half < 0.6f);
    graph.settings[kSunTurn].amount = -1.0f;
    CHECK(tall() == Approx(1.0f));

    // Into Tilt as well, which has the larger amount.
    graph.settings[kSunTurn].amount = 0.25f;
    graph.settings[kSunTilt].amount = 0.5f;
    level.wires = {{kLfoNode, -1, kLightNode, 0}, {kLfoNode, -1, kLightNode, 1}};
    FitToWires(level);
    CHECK(tall() == Approx(half));

    level.wires.clear();
    FitToWires(level);
    CHECK(tall() > 0.05f);
    CHECK(tall() < 0.2f);
}

TEST_CASE("Node prototype: the band's frame is its level, and its tallest bar the sound",
          "[prototype]")
{
    Graph graph = UnwiredGraph();
    for (const float share : {0.0f, 0.5f, 1.0f})
    {
        Set(graph, kBandLevel, share);
        CHECK(BandFigureOf(graph).level == Approx(share));
    }

    for (double seconds = 1.0; seconds < 4.0; seconds += 0.11)
    {
        MoveSettings(graph, seconds);
        const BandFigure band = BandFigureOf(graph);
        CHECK(*std::ranges::max_element(band.bars) == Approx(BeatAt(seconds)));
        CHECK(*std::ranges::min_element(band.bars) >= 0.0f);
    }
}

TEST_CASE("Node prototype: the sun crosses the sky with Turn, and its shadow falls the other way",
          "[prototype]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kSunTurn, 0.0f); // -180: behind the viewer
    CHECK(LightFigureOf(graph).across == Approx(-1.0f));
    CHECK(LightFigureOf(graph).shadowAway > 0.1f);
    CHECK_FALSE(LightFigureOf(graph).isInFront);

    Set(graph, kSunTurn, 0.5f); // 0: ahead
    CHECK(LightFigureOf(graph).across == Approx(0.0f));
    CHECK(LightFigureOf(graph).shadowAcross == Approx(0.0f).margin(1e-5));
    CHECK(LightFigureOf(graph).shadowAway < -0.1f);
    CHECK(LightFigureOf(graph).isInFront);

    Set(graph, kSunTurn, 0.75f); // 90: to the right
    CHECK(LightFigureOf(graph).across == Approx(0.5f));
    CHECK(LightFigureOf(graph).shadowAcross < -0.1f);
    CHECK(LightFigureOf(graph).shadowAway == Approx(0.0f).margin(1e-5));

    Set(graph, kSunTurn, 1.0f);
    CHECK(LightFigureOf(graph).across == Approx(1.0f));
}

TEST_CASE("Node prototype: the sun is higher with Tilt, and its shadow shorter", "[prototype]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kSunTilt, 0.0f);
    const LightFigure low = LightFigureOf(graph);
    Set(graph, kSunTilt, 0.5f);
    const LightFigure middle = LightFigureOf(graph);
    Set(graph, kSunTilt, 1.0f);
    const LightFigure high = LightFigureOf(graph);

    CHECK(low.up == Approx(5.0f / 90.0f));
    CHECK(middle.up == Approx(0.5f));
    CHECK(high.up == Approx(85.0f / 90.0f));
    CHECK(low.ShadowLength() > 0.8f);
    CHECK(low.ShadowLength() <= 1.0f);
    CHECK(middle.ShadowLength() == Approx(0.4f)); // one block long: 1 / (1 + 1.5)
    CHECK(high.ShadowLength() < 0.1f);
}

TEST_CASE("Node prototype: the sun is drawn where Turn and Tilt put it", "[prototype]")
{
    // The middle of what's black in the sky, in shares of the display.
    const auto sunIn = [](const Graph& graph) {
        const Dots dots = DotsOf(graph, {Screen::Light, kSunLevel, kLightNode});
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

TEST_CASE("Node prototype: contrast takes the greys out of the ball", "[prototype]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kContrast, 0.0f);
    CHECK(ContrastFigureOf(graph).greyHalf == Approx(1.0f)); // grey from edge to edge
    Set(graph, kContrast, 0.5f);
    CHECK(ContrastFigureOf(graph).greyHalf == Approx(0.4f));
    Set(graph, kContrast, 1.0f);
    CHECK(ContrastFigureOf(graph).greyHalf == Approx(0.25f));

    const Dots ball = DotsOf(graph, {Screen::Contrast, 0, kContrastNode});
    CHECK(ball.IsBlack(28, 19));
    CHECK_FALSE(ball.IsBlack(46, 19));
}

TEST_CASE("Node prototype: each octave gives the mountain more bumps", "[prototype]")
{
    Graph graph = UnwiredGraph();
    int before = 0;
    for (int count = 1; count <= OctavesFigure::kMost; ++count)
    {
        Set(graph, kOctaves, static_cast<float>(count - 1) / 6.0f);
        const OctavesFigure octaves = OctavesFigureOf(graph);
        const int peaks = PeaksIn(octaves);
        CAPTURE(count, peaks, before);
        CHECK(octaves.count == Approx(static_cast<float>(count)));
        CHECK((count == 1 ? peaks == 1 : peaks >= before));
        CHECK(octaves.HeightAt(0.0f) == Approx(0.0f));
        CHECK(octaves.HeightAt(1.0f) == Approx(0.0f));
        before = peaks;
    }
    CHECK(before > 10);

    const OctavesFigure between{.count = 4.5f};
    CHECK(between.ShareOfOctave(3) == Approx(1.0f));
    CHECK(between.ShareOfOctave(4) == Approx(0.5f));
    CHECK(between.ShareOfOctave(5) == Approx(0.0f));
}

TEST_CASE("Node prototype: a wire moves a display just as it moves the value", "[prototype]")
{
    Graph graph = MakeLandscapeGraph();
    graph.settings[kLfoRate].value = 0.4f;
    graph.settings[kSunTurn].amount = 0.5f;
    std::vector<float> places;
    for (double seconds = 0.1; seconds < 3.0; seconds += 0.1)
    {
        MoveSettings(graph, seconds);
        const float across = LightFigureOf(graph).across;
        CHECK(across == Approx(graph.settings[kSunTurn].now / 180.0f));
        places.push_back(across);
    }
    CHECK(std::ranges::max(places) - std::ranges::min(places) > 0.8f);

    // The band into Contrast, in the scene.
    Level& scene = graph.levels.front();
    scene.wires.push_back({kBandNode, -1, kContrastNode, 1});
    FitToWires(scene);
    MoveSettings(graph, 3.0 * 60.0 / 124.0 + 0.001); // on a hit
    const float onHit = ContrastFigureOf(graph).greyHalf;
    MoveSettings(graph, 3.9 * 60.0 / 124.0);
    CHECK(ContrastFigureOf(graph).greyHalf > onHit + 0.1f);
}

TEST_CASE("Node prototype: a group shows the display of the node inside that it names",
          "[prototype]")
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

TEST_CASE("Node prototype: only drawings of settings are displays", "[prototype]")
{
    for (const Screen screen : {Screen::Scope, Screen::Band, Screen::Octaves, Screen::Contrast,
                                Screen::Lfo, Screen::Light})
        CHECK(IsDisplay(screen));
    for (const Screen screen : {Screen::None, Screen::Noise, Screen::Contours, Screen::Picture})
        CHECK_FALSE(IsDisplay(screen));
}

TEST_CASE("Node prototype: a display answers its slider in the same frame, and rests with it",
          "[prototype]")
{
    struct Case {
        ScreenShown shown{};
        SettingPlace setting{};
        bool isStill{true}; //!< Nothing in it moves by itself.
    };
    const Case tried = GENERATE(Case{{Screen::Light, kSunLevel, kLightNode}, kSunTurn},
                                Case{{Screen::Light, kSunLevel, kLightNode}, kSunTilt},
                                Case{{Screen::Contrast, 0, kContrastNode}, kContrast},
                                Case{{Screen::Octaves, 0, kOctavesNode}, kOctaves},
                                Case{{Screen::Band, 0, kBandNode}, kBandLevel, false},
                                Case{kLfoShown, kLfoRate, false});
    Graph graph = UnwiredGraph();
    Set(graph, tried.setting, 0.4f);
    const std::vector<std::uint8_t> before = DotsOf(graph, tried.shown).Bytes();
    Set(graph, tried.setting, 0.55f);
    const std::vector<std::uint8_t> after = DotsOf(graph, tried.shown).Bytes();
    CHECK(before != after);

    MoveSettings(graph, 1.31);
    CHECK((DotsOf(graph, tried.shown).Bytes() == after) == tried.isStill);
}

TEST_CASE("Node prototype: a display's dots are each one big pixel, wherever its node is",
          "[prototype]")
{
    const int level = GENERATE(0, 1, 2);
    const int node = level == 0 ? kOctavesNode : (level == 1 ? kSunNode : kLightNode);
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

TEST_CASE("Node prototype: a display on a turned node is the same drawing, narrower", "[prototype]")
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

TEST_CASE("Node prototype: greys are a pattern of black and white dots", "[prototype]")
{
    const DotsPlace place{.wide = 8,
                          .tall = 8,
                          .canvas = {.wide = 8.0f, .tall = 8.0f, .isDots = true}};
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

TEST_CASE("Node prototype: alike parts of a display are alike in dots", "[prototype]")
{
    Graph graph = UnwiredGraph();
    Set(graph, kBandLevel, 1.0f);
    const int wide = GENERATE(45, 61, 74, 75, 118, 240);
    const Dots dots = DotsOf(graph, {Screen::Band, 0, kBandNode}, wide, wide / 2);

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

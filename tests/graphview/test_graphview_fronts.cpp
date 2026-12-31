// Which nodes' fronts the app can draw its controls on, and where those go in the window
// (graphview/Fronts.hpp).

#include "graphview/Fronts.hpp"
#include "graphview/Trail.hpp"
#include "graphview/desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

using namespace gv::graphview;
using Catch::Approx;

namespace {

auto Fronts(const Desk& desk) -> std::vector<Front>
{
    return FrontsOf(desk.graph, desk.PlacedHere(), desk.view, kWindowWide, kWindowTall);
}

/// With the node in the middle, and `scale` points in one of its units.
void LookFrom(Desk& desk, int node, float scale)
{
    const float distance = desk.view.DistanceFor(kWindowWide / scale, kWindowTall / scale);
    desk.view.Jump({desk.NodeAt(node).centre, distance});
}

} // namespace

TEST_CASE("fronts: a control goes where its row is, at any zoom", "[graphview][fronts]")
{
    Desk desk;
    const float scale = GENERATE(0.5f, 1.0f, 2.5f);
    LookFrom(desk, kNoiseNode, scale);

    Node& node = desk.NodeAt(kNoiseNode);
    node.rows[1].controlHeight = 30.0f;
    const Front front = Fronts(desk)[kNoiseNode];
    REQUIRE(front.node == kNoiseNode);
    CHECK(front.isClear);
    CHECK(front.scale == Approx(scale).epsilon(0.001));

    const Rect inWindow = ControlBoxIn(front, node, 1);
    const Rect onNode = ControlBoxOf(node, 1);
    CHECK(onNode.top - onNode.bottom == 30.0f);
    const Pointer low = desk.Seen(kNoiseNode, {onNode.left, onNode.bottom, node.half.z});
    const Pointer high = desk.Seen(kNoiseNode, {onNode.right, onNode.top, node.half.z});
    CHECK(inWindow.left == Approx(low.x).margin(0.01));
    CHECK(inWindow.bottom == Approx(low.y).margin(0.01));
    CHECK(inWindow.right == Approx(high.x).margin(0.01));
    CHECK(inWindow.top == Approx(high.y).margin(0.01));
}

TEST_CASE("fronts: a steady view pans by whole pixels, and zooms freely", "[graphview][fronts]")
{
    Desk desk;
    SteadyView steady;
    constexpr float kPixelsHigh = kWindowTall / 2.0f;
    const Look first = desk.view.Now();
    const float pixel = desk.view.HeightSeen() / kPixelsHigh;
    CHECK(steady.Follow(desk.view, kPixelsHigh).Now().at == first.at);

    desk.view.Jump({first.at + Vec3{pixel * 2.4f, pixel * -0.6f, 0.0f}, first.distance});
    const Vec3 panned = steady.Follow(desk.view, kPixelsHigh).Now().at;
    CHECK(panned.x == Approx(first.at.x + pixel * 2.0f));
    CHECK(panned.y == Approx(first.at.y - pixel));

    const Look closer{first.at + Vec3{pixel * 0.3f, 0.0f, 0.0f}, first.distance * 0.9f};
    desk.view.Jump(closer);
    CHECK(steady.Follow(desk.view, kPixelsHigh).Now().at == closer.at);
}

TEST_CASE("fronts: none is clear that's turned, covered, tiny or out of sight",
          "[graphview][fronts]")
{
    Desk desk;
    LookFrom(desk, kNoiseNode, 1.0f);
    Node& node = desk.NodeAt(kNoiseNode);
    Node& other = desk.NodeAt(kOctavesNode);
    REQUIRE(Fronts(desk)[kNoiseNode].isClear);

    SECTION("turned a little, or right round")
    {
        node.turn = GENERATE(0.06f, -0.06f, 2.0f * kQuarterTurn);
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
    SECTION("tipped")
    {
        node.tip = 0.06f;
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
    SECTION("turned and tipped, which can leave it as wide for its height as before")
    {
        node.turn = 0.32f;
        for (node.tip = -0.8f; node.tip < 0.8f; node.tip += 0.0005f)
            REQUIRE_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
    SECTION("partly behind another, which is clear itself")
    {
        other.centre = node.centre + Vec3{node.half.x + other.half.x - 4.0f, 0.0f, 8.0f};
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
        CHECK(Fronts(desk)[kOctavesNode].isClear);
    }
    SECTION("only its name shows")
    {
        node.isCollapsed = true;
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
    SECTION("from too far to read it")
    {
        LookFrom(desk, kNoiseNode, 0.3f);
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
    SECTION("outside the window")
    {
        node.centre.x += 3000.0f;
        CHECK_FALSE(Fronts(desk)[kNoiseNode].isClear);
    }
}

TEST_CASE("fronts: the trail and the button that turns every node come first",
          "[graphview][fronts]")
{
    const Desk desk;
    const Rect trail = TrailTo(desk.graph, 0, kWindowTall).front().box;
    const Rect button = TurnButton(kWindowWide);
    const auto isUnder = [&](const Rect& box) {
        return IsUnderSigns(desk.graph, 0, kWindowWide, kWindowTall, box);
    };

    CHECK(isUnder({trail.left - 50.0f, trail.bottom, trail.left + 1.0f, trail.top}));
    CHECK(isUnder({button.left, button.top - 1.0f, button.right, button.top + 50.0f}));
    CHECK_FALSE(isUnder({button.left, button.top + 1.0f, button.right, button.top + 50.0f}));
}

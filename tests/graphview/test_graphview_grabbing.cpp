// Which pin or wire of the 3D graph (src/graphview/) a press takes, and that what stands out under
// the pointer is always that.

#include "graphview/desk.hpp"

#include "graphview/Trail.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>

using namespace gv::graphview;

namespace {

constexpr Pin kNoiseOut{kNoiseNode, -1, false};
constexpr Pin kOctavesIn{kOctavesNode, 0, true};
constexpr Pin kLandscapeSpeed{kLandscapeNode, 1, true};
constexpr Pin kLandscapeHeight{kLandscapeNode, 2, true};

/// Of a slider with a pin beside it, from its left end: that's its pin's.
constexpr float kPinsBit = 9.0f;

auto By(Pointer from, float across, float up) -> Pointer
{
    return {from.x + across, from.y + up};
}

/// The pin that the wire in hand was taken at.
auto PinTaken(const Desk& desk, const std::optional<WireInHand>& held) -> std::optional<Pin>
{
    if (!held)
        return std::nullopt;
    if (held->lifted < 0)
        return held->fixed;

    const Level& level = desk.graph.levels[static_cast<std::size_t>(held->level)];
    const Wire& wire = level.wires[static_cast<std::size_t>(held->lifted)];
    return Pin{wire.to, wire.toRow, true};
}

/// `pixels` across for a node of the scene, in a window whose pixels are this many points wide.
void ZoomOutTo(Desk& desk, float pixels, float pixel)
{
    desk.hands.SetWindow(kWindowWide, kWindowTall, pixel);
    const Look start = desk.view.Now();
    const float unitsWide = 2.0f * desk.NodeAt(kNoiseNode).half.x;
    const float wide = unitsWide * kWindowTall / desk.view.HeightSeen() / pixel;
    desk.view.Jump({start.at, start.distance * wide / pixels});
    desk.hands.Step(0.0f);
}

} // namespace

TEST_CASE("3D graph: what stands out under the pointer is what a press takes", "[graphview]")
{
    const int level = GENERATE(0, 1);
    const int quarters = GENERATE(0, 1, 2);
    const float closer = GENERATE(0.25f, 0.5f, 1.0f, 2.0f);
    CAPTURE(level, quarters, closer);
    Desk desk(level);
    desk.TurnAll(quarters);
    desk.hands.Move({kWindowWide * 0.5f, kWindowTall * 0.5f});
    desk.hands.Zoom(closer);
    desk.Wait(0.5f);
    if (desk.hands.LevelHere() != level)
        return; // that far out, it's the group's own level that's worked in

    int pins = 0;
    int wires = 0;
    for (float x = 5.0f; x < kWindowWide; x += 13.0f)
    {
        for (float y = 5.0f; y < kWindowTall; y += 11.0f)
        {
            const Pointer at{x, y};
            const std::optional<Pin> pin = desk.hands.PinToTake(at);
            const std::optional<WireSeen> wire = desk.hands.WireUnder(at);
            const bool isOnTurn = Contains(TurnButton(kWindowWide), at);
            if (isOnTurn)
                continue;

            desk.hands.PressLeft(at, 1);
            INFO("at " << x << ", " << y);
            CHECK(PinTaken(desk, desk.hands.WireHeld()) == pin);
            if (wire)
            {
                desk.hands.LetGo();
                const std::vector<WireSeen> picked = desk.hands.WiresPicked();
                REQUIRE(picked.size() == 1);
                CHECK(picked.front().place == wire->place);
                CHECK_FALSE(pin);
            }
            desk.hands.PutBack();
            REQUIRE(desk.hands.LevelHere() == level); // a click on the trail goes elsewhere
            pins += pin ? 1 : 0;
            wires += wire ? 1 : 0;
        }
    }
    CHECK(pins > 0);
    CHECK(wires > 0);
}

TEST_CASE("3D graph: a pin is easiest to take from outside its node, an output most of all",
          "[graphview]")
{
    Desk desk;
    const Pointer output = desk.Seen(kNoiseOut);
    const Pointer input = desk.Seen(kLandscapeHeight);

    CHECK(desk.hands.PinToTake(By(output, 23.0f, 0.0f)) == kNoiseOut);
    CHECK(desk.hands.PinToTake(By(output, 12.0f, 18.0f)) == kNoiseOut);
    CHECK_FALSE(desk.hands.PinToTake(By(output, 34.0f, 0.0f)));
    CHECK(desk.hands.PinToTake(By(input, -15.0f, 0.0f)) == kLandscapeHeight);
    CHECK_FALSE(desk.hands.PinToTake(By(input, -23.0f, 0.0f)));

    // Over the node there are other things to press.
    CHECK_FALSE(desk.hands.PinToTake(By(output, -15.0f, -14.0f)));
    CHECK_FALSE(desk.hands.PinToTake(By(input, 18.0f, 0.0f)));
}

// Where one ends beside its own pin, the pin has the last bit by the node's side.
TEST_CASE("3D graph: a slider keeps its presses up to its ends", "[graphview]")
{
    const float pixelsWide = GENERATE(30.0f, 45.0f, 80.0f, 160.0f, 400.0f);
    CAPTURE(pixelsWide);
    Desk desk;
    ZoomOutTo(desk, pixelsWide, 1.0f);
    const Node& node = desk.NodeAt(kLandscapeNode);
    const Rect groove = GrooveOf(node, kLandscapeSpeed.row);

    for (const float end : {groove.left + kPinsBit, groove.right})
    {
        const Pointer at = desk.Seen(kLandscapeNode, {end, groove.bottom, node.half.z});
        CHECK_FALSE(desk.hands.PinToTake(at));
        desk.hands.PressLeft(at, 1);
        CHECK_FALSE(desk.hands.WireHeld());
        desk.hands.PutBack();
    }
}

TEST_CASE("3D graph: a wire that's let go on a slider's end goes in the pin beside it",
          "[graphview]")
{
    Desk desk;
    ZoomOutTo(desk, 45.0f, 1.0f);
    const Node& node = desk.NodeAt(kLandscapeNode);
    const Rect groove = GrooveOf(node, kLandscapeSpeed.row);
    const Pointer end =
        desk.Seen(kLandscapeNode, {groove.left + kPinsBit, groove.bottom, node.half.z});
    REQUIRE_FALSE(desk.hands.PinToTake(end)); // a press there is the slider's

    desk.hands.PressLeft(desk.Seen(kNoiseOut), 1);
    desk.hands.Move(end);
    REQUIRE(desk.hands.WireHeld());
    CHECK(desk.hands.WireHeld()->over == kLandscapeSpeed);
}

TEST_CASE("3D graph: a pin reaches no further over the node beside it than over its own",
          "[graphview]")
{
    Desk desk;
    const Pointer output = desk.Seen(kNoiseOut);
    const Pointer beside = By(output, 20.0f, 0.0f);
    REQUIRE(desk.hands.PinToTake(beside) == kNoiseOut); // open ground

    const Vec3 pin = PlaceOf(SeeLevel(desk.graph, desk.PlacedHere(), desk.view), kNoiseOut);
    const float unitsPerPoint = desk.view.HeightSeen() / kWindowTall;
    Node& neighbour = desk.NodeAt(kLandscapeNode);
    neighbour.centre.x = pin.x + 10.0f * unitsPerPoint + neighbour.half.x;
    neighbour.centre.y = pin.y - neighbour.half.y * 0.9f; // its title is beside the pin
    neighbour.centre.z = pin.z - neighbour.half.z - 1.0f; // further back: it doesn't hide the pin
    const Vec3 half = neighbour.half;
    REQUIRE(desk.Seen(kLandscapeNode, {-half.x, half.y * 0.9f, half.z}).x < beside.x - 2.0f);
    CHECK_FALSE(desk.hands.PinToTake(beside) == kNoiseOut);
}

TEST_CASE("3D graph: pins that are close share the way between them", "[graphview]")
{
    Desk desk;
    const Pointer upper = desk.Seen(kLandscapeSpeed);
    const Pointer lower = desk.Seen(kLandscapeHeight);
    const float gap = upper.y - lower.y;
    REQUIRE(gap > 4.0f);
    REQUIRE(gap < 60.0f);

    CHECK(desk.hands.PinToTake(By(lower, 0.0f, gap * 0.5f - 1.0f)) == kLandscapeHeight);
    CHECK(desk.hands.PinToTake(By(lower, 0.0f, gap * 0.5f + 1.0f)) == kLandscapeSpeed);
}

TEST_CASE("3D graph: from far out a node's own output can still be taken, from outside",
          "[graphview]")
{
    const float pixel = GENERATE(1.0f, 2.0f);
    CAPTURE(pixel);
    Desk desk;
    ZoomOutTo(desk, 18.0f, pixel);
    const Pointer output = desk.Seen(kNoiseOut);
    const Pointer middle = desk.Seen(kNoiseNode, {});

    CHECK(desk.hands.PinToTake(By(output, 3.0f * pixel, 0.0f)) == kNoiseOut);
    CHECK_FALSE(desk.hands.PinToTake(desk.Seen(kOctavesIn)));
    CHECK_FALSE(desk.hands.PinToTake(middle)); // a press on it moves it
    CHECK_FALSE(desk.hands.PinToTake(By(output, -kPinHalf, 0.0f)));

    ZoomOutTo(desk, 5.0f, pixel); // it's only a speck
    CHECK_FALSE(desk.hands.PinToTake(By(desk.Seen(kNoiseOut), 1.0f, 0.0f)));
}

TEST_CASE("3D graph: a pin under another node can't be taken there", "[graphview]")
{
    Desk desk;
    const PlacedLevel placed = desk.PlacedHere();
    const Vec3 pin = PlaceOf(SeeLevel(desk.graph, placed, desk.view), kNoiseOut);
    REQUIRE(desk.hands.PinToTake(desk.Seen(kNoiseOut)) == kNoiseOut);

    desk.NodeAt(kLandscapeNode).centre = {pin.x, pin.y, desk.NodeAt(kLandscapeNode).centre.z};
    CHECK_FALSE(desk.hands.PinToTake(desk.Seen(kNoiseOut)) == kNoiseOut);
}

TEST_CASE("3D graph: a pin with a wire in it lights that up too, as a press picks it up",
          "[graphview]")
{
    Desk desk;
    const Vec3 colour{0.1f, 0.6f, 0.3f};
    const int height = WireInto(desk.LevelHere(), kLandscapeHeight);
    REQUIRE(height >= 0);
    REQUIRE(WireInto(desk.LevelHere(), kLandscapeSpeed) < 0);

    CHECK(desk.hands.LightPinToTake(desk.Seen(kLandscapeHeight), colour));
    REQUIRE(desk.hands.Lit().size() == 1);
    CHECK(desk.hands.Lit().back().wire == height);
    CHECK(desk.hands.Lit().back().pins == std::vector{kLandscapeHeight});

    CHECK(desk.hands.LightPinToTake(desk.Seen(kLandscapeSpeed), colour));
    CHECK(desk.hands.Lit().back().wire < 0); // a new one starts there
    CHECK(desk.hands.Lit().back().pins == std::vector{kLandscapeSpeed});

    CHECK_FALSE(desk.hands.LightPinToTake(desk.Seen(kLandscapeNode, {}), colour));
    CHECK(desk.hands.Lit().size() == 2);
}

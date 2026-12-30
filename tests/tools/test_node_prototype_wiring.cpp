// The node prototype's wires (tools/node_prototype): dragging them from pin to pin, and what the
// numbers on them move. The ways they take are in test_node_prototype_route.cpp.

#include "node_prototype_desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gv::prototype;
using Catch::Approx;

namespace {

constexpr Pin kBandOut{kBandNode, -1, false};
constexpr Pin kNoiseOut{kNoiseNode, -1, false};
constexpr Pin kOctavesOut{kOctavesNode, -1, false};
constexpr Pin kOctavesIn{kOctavesNode, 0, true};
constexpr Pin kLandscapeField{kLandscapeNode, 0, true};
constexpr Pin kLandscapeSpeed{kLandscapeNode, 1, true};
constexpr Pin kLandscapeHeight{kLandscapeNode, 2, true};
constexpr Pin kLandscapeHaze{kLandscapeNode, 3, true};
constexpr Pin kContrastIn{kContrastNode, 1, true};
constexpr Pin kLfoRateIn{kLfoNode, 0, true};
constexpr Pin kLightTurn{kLightNode, 0, true};
constexpr Pin kLightTilt{kLightNode, 1, true};
constexpr Pointer kNowhere{720.0f, 830.0f};

auto Has(const Level& level, const Wire& wire) -> bool
{
    return std::ranges::find(level.wires, wire) != level.wires.end();
}

struct Range {
    float low{0.0f}, high{0.0f};
};

/// The lowest and highest a setting goes in ten seconds.
auto RangeOf(Desk& desk, SettingPlace place) -> Range
{
    Range range{1e9f, -1e9f};
    for (int frame = 0; frame < 600; ++frame)
    {
        desk.Wait(0.01f);
        const float now = desk.graph.settings[place].now;
        range = {std::min(range.low, now), std::max(range.high, now)};
    }
    return range;
}

} // namespace

TEST_CASE("Node prototype: a wire dragged from pin to pin follows the hand, then connects",
          "[prototype]")
{
    Desk desk;
    const bool isBackwards = GENERATE(false, true);
    const Pointer output = desk.Seen(kBandOut);
    const Pointer input = desk.Seen(kLandscapeSpeed);
    desk.hands.PressLeft(isBackwards ? input : output, 1);
    REQUIRE(desk.hands.WireHeld());

    desk.hands.Move({600.0f, 700.0f});
    const Pointer loose = desk.InWindow(desk.hands.WireHeld()->loose);
    CHECK(loose.x == Approx(600.0f).margin(0.1));
    CHECK(loose.y == Approx(700.0f).margin(0.1));

    desk.hands.Move(isBackwards ? output : input);
    CHECK(desk.hands.WireHeld()->over == (isBackwards ? kBandOut : kLandscapeSpeed));
    desk.hands.LetGo();
    CHECK_FALSE(desk.hands.WireHeld());
    CHECK(Has(desk.LevelHere(), {kBandNode, -1, kLandscapeNode, 1}));
    CHECK(Has(desk.LevelHere(), {kBandNode, -1, kLandscapeNode, 2}));
}

TEST_CASE("Node prototype: an input holds one wire, and a new one takes its place", "[prototype]")
{
    Desk desk;
    const std::size_t before = desk.LevelHere().wires.size();
    desk.Drag(desk.Seen(kNoiseOut), desk.Seen(kLandscapeField));
    CHECK(desk.LevelHere().wires.size() == before);
    CHECK(Has(desk.LevelHere(), {kNoiseNode, -1, kLandscapeNode, 0}));
    CHECK_FALSE(Has(desk.LevelHere(), {kOctavesNode, -1, kLandscapeNode, 0}));
}

TEST_CASE("Node prototype: a wire picked up at its input goes in another, or comes out",
          "[prototype]")
{
    Desk desk;
    const Wire height{kBandNode, -1, kLandscapeNode, 2};
    REQUIRE(Has(desk.LevelHere(), height));
    const std::size_t before = desk.LevelHere().wires.size();

    SECTION("in another")
    {
        desk.Drag(desk.Seen(kLandscapeHeight), desk.Seen(kLandscapeHaze));
        CHECK(desk.LevelHere().wires.size() == before);
        CHECK(Has(desk.LevelHere(), {kBandNode, -1, kLandscapeNode, 3}));
    }
    SECTION("over nothing")
    {
        desk.Drag(desk.Seen(kLandscapeHeight), kNowhere);
        CHECK(desk.LevelHere().wires.size() == before - 1);
    }
    CHECK_FALSE(Has(desk.LevelHere(), height));
}

TEST_CASE("Node prototype: a wire isn't changed by a click on its pin, or by Esc", "[prototype]")
{
    Desk desk;
    const std::vector<Wire> before = desk.LevelHere().wires;
    desk.hands.PressLeft(desk.Seen(kLandscapeHeight), 1);
    desk.hands.LetGo();
    CHECK(desk.LevelHere().wires == before);

    desk.hands.PressLeft(desk.Seen(kLandscapeHeight), 1);
    desk.hands.Move(kNowhere);
    desk.hands.GoUp();
    desk.hands.LetGo();
    CHECK(desk.LevelHere().wires == before);
}

TEST_CASE("Node prototype: wires of the wrong kind are refused", "[prototype]")
{
    Desk desk;
    const std::vector<Wire> before = desk.LevelHere().wires;
    desk.Drag(desk.Seen(kBandOut), desk.Seen(kLandscapeField));         // a number into a field
    desk.Drag(desk.Seen(kBandOut), desk.Seen(kNoiseOut));               // two outputs
    desk.Drag(desk.Seen(kLandscapeHeight), desk.Seen(kLandscapeField)); // picked up first
    CHECK(desk.LevelHere().wires == before);
}

TEST_CASE("Node prototype: wires that would make a loop are refused", "[prototype]")
{
    Desk desk;
    const std::vector<Wire> before = desk.LevelHere().wires;
    desk.Drag(desk.Seen(kOctavesOut), desk.Seen(kOctavesIn));
    CHECK(desk.LevelHere().wires == before);

    // Through another node: a Light that gave a number couldn't move the LFO that moves it.
    Desk inside(2);
    inside.NodeAt(kLightNode).output = Carries::Number;
    std::erase_if(inside.LevelHere().wires,
                  [](const Wire& wire) { return wire.from == kLightNode; });
    const std::vector<Wire> unchanged = inside.LevelHere().wires;
    inside.Drag(inside.Seen({kLightNode, -1, false}), inside.Seen(kLfoRateIn));
    CHECK(inside.LevelHere().wires == unchanged);

    // With the LFO unplugged, it could.
    Unplug(inside.LevelHere(), WireInto(inside.LevelHere(), kLightTurn));
    inside.Drag(inside.Seen({kLightNode, -1, false}), inside.Seen(kLfoRateIn));
    CHECK(Has(inside.LevelHere(), {kLightNode, -1, kLfoNode, 0}));
}

TEST_CASE("Node prototype: a press near a pin takes a wire, and further off moves the node",
          "[prototype]")
{
    Desk desk;
    const Vec3 before = desk.NodeAt(kLandscapeNode).centre;
    const Pointer pin = desk.Seen(kLandscapeHeight);
    for (const Pointer off : {Pointer{12.0f, 0.0f}, Pointer{-12.0f, 0.0f}, Pointer{0.0f, 9.0f}})
    {
        desk.hands.PressLeft({pin.x + off.x, pin.y + off.y}, 1);
        CHECK(desk.hands.WireHeld());
        desk.hands.LetGo();
    }

    desk.Drag({pin.x + 20.0f, pin.y + 2.0f}, {pin.x + 60.0f, pin.y + 2.0f});
    CHECK(desk.NodeAt(kLandscapeNode).centre.x > before.x + 10.0f);
}

TEST_CASE("Node prototype: a pin can be taken unless its side is turned away", "[prototype]")
{
    const int quarters = GENERATE(0, 1, 2, 3);
    const int level = GENERATE(0, 1);
    Desk desk(level);
    desk.TurnAll(quarters);
    for (int node = 0; node < static_cast<int>(desk.LevelHere().nodes.size()); ++node)
    {
        for (const Pin& pin : PinsOf(desk.LevelHere(), node))
        {
            desk.hands.PressLeft(desk.Seen(pin), 1);
            CHECK(desk.hands.WireHeld().has_value() == (quarters != (pin.isInput ? 3 : 1)));
            desk.hands.LetGo();
        }
    }
}

TEST_CASE("Node prototype: a node too small to show its pins is moved, not unplugged",
          "[prototype]")
{
    const float pixel = GENERATE(1.0f, 3.0f); // points
    Desk desk;
    desk.hands.SetWindow(kWindowWide, kWindowTall, pixel);
    const Look start = desk.view.Now();
    const float unitsWide = 2.0f * desk.NodeAt(kLandscapeNode).half.x;
    const float pixelsWide = unitsWide * kWindowTall / desk.view.HeightSeen() / pixel;
    const auto takesWireAt = [&](float pixels) {
        desk.view.Jump({start.at, start.distance * pixelsWide / pixels});
        desk.hands.Step(0.0f);
        desk.hands.PressLeft(desk.Seen(kLandscapeSpeed), 1);
        const bool hasWire = desk.hands.WireHeld().has_value();
        desk.hands.LetGo();
        return hasWire;
    };

    CHECK(takesWireAt(30.0f));
    CHECK_FALSE(takesWireAt(22.0f));
}

TEST_CASE("Node prototype: a wire can be taken, or let go, on a pin's name", "[prototype]")
{
    Desk desk;
    desk.TurnAll(1);
    const PlacedLevel placed = desk.PlacedHere();
    const std::vector<Tag> tags = TagsOf(SeeLevel(desk.graph, placed, desk.view), kLandscapeNode);
    const auto middleOf = [&](std::size_t tag) {
        const Rect& box = tags[tag].box;
        return desk.InWindow(
            {(box.left + box.right) * 0.5f, (box.bottom + box.top) * 0.5f, kWirePlane});
    };

    REQUIRE(tags[2].pin == kLandscapeHeight);
    REQUIRE(tags[3].pin == kLandscapeHaze);
    desk.Drag(middleOf(2), middleOf(3));
    CHECK(Has(desk.LevelHere(), {kBandNode, -1, kLandscapeNode, 3}));
}

TEST_CASE("Node prototype: a wire stays in the hand while every node turns", "[prototype]")
{
    Desk desk;
    desk.TurnAll(3);
    desk.hands.PressLeft(desk.Seen(kBandOut), 1);
    desk.hands.Move(kNowhere);
    desk.TurnAll(2);
    REQUIRE(desk.hands.SideShown() == Side::Inputs);
    REQUIRE(desk.hands.WireHeld());

    desk.hands.Move(desk.Seen(kContrastIn));
    desk.hands.LetGo();
    CHECK(Has(desk.LevelHere(), {kBandNode, -1, kContrastNode, 1}));
}

TEST_CASE("Node prototype: undo and redo step through wires, and leave the rest alone",
          "[prototype]")
{
    Desk desk;
    const std::vector<Wire> first = desk.LevelHere().wires;
    desk.Drag(desk.Seen(kBandOut), desk.Seen(kLandscapeSpeed));
    const std::vector<Wire> second = desk.LevelHere().wires;
    desk.Drag(desk.Seen(kLandscapeHeight), kNowhere);
    const std::vector<Wire> third = desk.LevelHere().wires;
    REQUIRE(second != first);
    REQUIRE(third != second);
    desk.graph.settings[kGroupHaze].value = 0.9f;
    desk.NodeAt(kNoiseNode).centre.x -= 40.0f;
    const float moved = desk.NodeAt(kNoiseNode).centre.x;

    desk.hands.UndoWiring();
    CHECK(desk.LevelHere().wires == second);
    desk.hands.UndoWiring();
    CHECK(desk.LevelHere().wires == first);
    CHECK_FALSE(desk.NodeAt(kLandscapeNode).rows[1].hasAmount);
    desk.hands.UndoWiring();
    CHECK(desk.LevelHere().wires == first);

    desk.hands.RedoWiring();
    CHECK(desk.LevelHere().wires == second);
    CHECK(desk.NodeAt(kLandscapeNode).rows[1].hasAmount);
    desk.hands.RedoWiring();
    CHECK(desk.LevelHere().wires == third);
    CHECK(desk.graph.settings[kGroupHaze].value == 0.9f);
    CHECK(desk.NodeAt(kNoiseNode).centre.x == moved);

    // Something new, and there's nothing to redo.
    desk.hands.UndoWiring();
    desk.Drag(desk.Seen(kNoiseOut), desk.Seen(kLandscapeField));
    const std::vector<Wire> fourth = desk.LevelHere().wires;
    desk.hands.RedoWiring();
    CHECK(desk.LevelHere().wires == fourth);
}

TEST_CASE("Node prototype: the LFO moves the slider it's plugged into, and no other", "[prototype]")
{
    Desk desk(2);
    const Setting& turn = desk.graph.settings[kSunTurn];
    const Setting& tilt = desk.graph.settings[kSunTilt];
    CHECK(RangeOf(desk, kSunTurn).high == Approx(turn.value + 45.0f).margin(1.0));
    CHECK(RangeOf(desk, kSunTurn).low == Approx(turn.value - 45.0f).margin(1.0));
    CHECK(RangeOf(desk, kSunTilt).high == Approx(32.0f));

    desk.Drag(desk.Seen(kLightTurn), desk.Seen(kLightTilt));
    CHECK(RangeOf(desk, kSunTilt).high == Approx(tilt.high).margin(1.0));
    CHECK(RangeOf(desk, kSunTurn).high == turn.value);
    CHECK(RangeOf(desk, kSunTurn).low == turn.value);

    desk.Drag(desk.Seen(kLightTilt), kNowhere);
    CHECK(RangeOf(desk, kSunTilt).high == tilt.value);
    CHECK(RangeOf(desk, kSunTilt).low == tilt.value);
}

TEST_CASE("Node prototype: amount 0 keeps a slider still, and 1 moves it over its whole range",
          "[prototype]")
{
    Desk desk(2);
    Setting& turn = desk.graph.settings[kSunTurn];
    turn.value = 0.0f;
    desk.graph.settings[kLfoRate].value = 0.5f;

    turn.amount = 0.0f;
    CHECK(RangeOf(desk, kSunTurn).low == 0.0f);
    CHECK(RangeOf(desk, kSunTurn).high == 0.0f);

    turn.amount = 1.0f;
    CHECK(RangeOf(desk, kSunTurn).low == Approx(turn.low).margin(1.0));
    CHECK(RangeOf(desk, kSunTurn).high == Approx(turn.high).margin(1.0));
    CHECK(turn.value == 0.0f); // the handle stays
}

TEST_CASE("Node prototype: a slider's amount is set by hand, from -1 to 1", "[prototype]")
{
    Desk desk(2);
    const Rect groove = AmountGrooveOf(desk.NodeAt(kLightNode), 0);
    const float front = desk.NodeAt(kLightNode).half.z;
    Setting& turn = desk.graph.settings[kSunTurn];
    const float value = turn.value;

    desk.hands.PressLeft(desk.Seen(kLightNode, {groove.left - 5.0f, groove.top, front}), 1);
    CHECK(turn.amount == -1.0f);
    desk.hands.Move(desk.Seen(kLightNode, {groove.right + 90.0f, groove.top, front}));
    CHECK(turn.amount == 1.0f);
    desk.hands.Move(
        desk.Seen(kLightNode, {(groove.left + groove.right) * 0.5f, groove.top, front}));
    CHECK(turn.amount == Approx(0.0f).margin(0.01));
    CHECK(turn.value == value);
}

TEST_CASE("Node prototype: what a wire moves on a group moves what's inside", "[prototype]")
{
    Desk desk;
    const Range height = RangeOf(desk, kHeight);
    CHECK(height.low == Approx(0.9f).margin(0.01));
    CHECK(height.high == Approx(1.145f).margin(0.02));
    CHECK(RangeOf(desk, kHaze).high == Approx(0.35f));

    // Unplugged outside, the ground is still, and follows the group's slider.
    desk.Drag(desk.Seen(kLandscapeHeight), kNowhere);
    desk.graph.settings[kGroupHeight].value = 1.7f;
    CHECK(RangeOf(desk, kHeight).low == Approx(1.7f));
    CHECK(RangeOf(desk, kHeight).high == Approx(1.7f));

    // Unplugged inside, it doesn't.
    Level& inside = desk.graph.levels[1];
    Unplug(inside, WireInto(inside, {1, 1, true}));
    CHECK(RangeOf(desk, kHeight).high == desk.graph.settings[kHeight].value);
}

TEST_CASE("Node prototype: an amount comes and goes with its wire, under a node that stays put",
          "[prototype]")
{
    Desk desk;
    const Node before = desk.NodeAt(kContrastNode);
    desk.Drag(desk.Seen(kBandOut), desk.Seen(kContrastIn));

    const Node& after = desk.NodeAt(kContrastNode);
    CHECK(after.rows[1].hasAmount);
    CHECK(after.half.y > before.half.y);
    CHECK(after.centre.y + after.half.y == Approx(before.centre.y + before.half.y));
    CHECK(after.centre.y + InputPin(after, 1).y == Approx(before.centre.y + InputPin(before, 1).y));

    desk.Drag(desk.Seen(kContrastIn), kNowhere);
    CHECK_FALSE(after.rows[1].hasAmount);
    CHECK(after.half.y == Approx(before.half.y));
    CHECK(after.centre.y == Approx(before.centre.y));
}

TEST_CASE("Node prototype: changing the LFO's rate doesn't make it jump", "[prototype]")
{
    Desk desk(2);
    desk.Wait(20.0f);
    const float before = LfoNow(desk.graph);
    desk.graph.settings[kLfoRate].value = 0.4f;
    desk.Wait(0.01f);
    CHECK(LfoNow(desk.graph) == Approx(before).margin(0.05));
}

// Picking several nodes and wires in the 3D graph (graphview/Picks.hpp), on the node prototype's
// demo graph.

#include "desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_all.hpp>

#include <set>

using namespace gv::graphview;
using Catch::Approx;

namespace {

/// A corner of the window where there's nothing, on any level.
constexpr Pointer kNowhere{12.0f, 12.0f};

struct PickDesk : Desk {
    using Desk::Desk;

    auto PickedNodes() const -> std::set<int>
    {
        std::set<int> picked;
        for (const Picked& node : hands.PicksSeen().nodes)
            picked.insert(node.node);
        return picked;
    }

    void Click(Pointer at, bool isAdding = false)
    {
        hands.PressLeft(at, 1, {.isAdding = isAdding});
        hands.LetGo();
    }

    auto TitleOf(int node) -> Pointer
    {
        return Seen(node, TitleAt(NodeAt(node)) + Vec3{4.0f, 4.0f, 0.0f});
    }

    /// On the wire into a node, just before its pin.
    auto OnWireInto(const Pin& pin) const -> Pointer
    {
        const Pointer at = Seen(pin);
        return {at.x - 18.0f, at.y};
    }
};

} // namespace

TEST_CASE("3D graph: clicks add a node to the picked ones, or take it away", "[graphview]")
{
    PickDesk desk;
    desk.Click(desk.TitleOf(kNoiseNode));
    desk.Click(desk.TitleOf(kBandNode), true);
    CHECK(desk.PickedNodes() == std::set{kNoiseNode, kBandNode});
    CHECK(desk.hands.PickedNode().node == -1); // not one of them alone
    CHECK(desk.hands.PickedNames().size() == 2);

    desk.Click(kNowhere, true); // a miss
    CHECK(desk.PickedNodes().size() == 2);
    desk.Click(desk.TitleOf(kNoiseNode), true);
    CHECK(desk.PickedNodes() == std::set{kBandNode});
    CHECK(desk.hands.PickedNode() == Picked{0, kBandNode});

    desk.Click(desk.TitleOf(kOctavesNode), true);
    desk.Click(desk.TitleOf(kBandNode)); // one of several, by itself
    CHECK(desk.PickedNodes() == std::set{kBandNode});
    desk.Click(kNowhere);
    CHECK(desk.PickedNodes().empty());

    // It's nodes or wires, as in the 2D graph.
    desk.Click(desk.TitleOf(kBandNode));
    desk.Click(desk.OnWireInto({kOctavesNode, 0, true}), true);
    CHECK(desk.PickedNodes().empty());
    CHECK(desk.hands.WiresPicked().size() == 1);
    desk.Click(desk.OnWireInto({kContrastNode, 0, true}), true);
    CHECK(desk.hands.WiresPicked().size() == 2);
    desk.Click(desk.OnWireInto({kOctavesNode, 0, true}), true);
    CHECK(desk.hands.WiresPicked().size() == 1);
    desk.Click(desk.TitleOf(kBandNode), true);
    CHECK(desk.PickedNodes() == std::set{kBandNode});
    CHECK(desk.hands.WiresPicked().empty());
}

TEST_CASE("3D graph: a group's edge and its insides are never picked with others", "[graphview]")
{
    PickDesk desk(1);
    REQUIRE(desk.NodeAt(0).id == kInputsNode);
    desk.Click(desk.TitleOf(0));
    CHECK(desk.PickedNodes() == std::set{0});
    desk.Click(desk.TitleOf(1), true);
    CHECK(desk.PickedNodes() == std::set{1});
    desk.Click(desk.TitleOf(0), true);
    CHECK(desk.PickedNodes() == std::set{1});

    // Back out, one there replaces what was picked in the group.
    desk.hands.Open(0);
    desk.Wait(0.2f);
    desk.Click(desk.TitleOf(kBandNode), true);
    CHECK(desk.hands.PicksSeen().nodes == std::vector{Picked{0, kBandNode}});
}

TEST_CASE("3D graph: all that's picked goes along with one of them", "[graphview]")
{
    PickDesk desk;
    const Vec3 noise = desk.NodeAt(kNoiseNode).centre;
    const Vec3 octaves = desk.NodeAt(kOctavesNode).centre;
    const Vec3 band = desk.NodeAt(kBandNode).centre;
    desk.Click(desk.TitleOf(kNoiseNode));
    desk.Click(desk.TitleOf(kOctavesNode), true);
    const Pointer from = desk.TitleOf(kOctavesNode);

    SECTION("moved, in one wish")
    {
        desk.hands.PressLeft(from, 1);
        desk.hands.Move({from.x + 50.0f, from.y - 70.0f});
        CHECK(desk.NodeAt(kNoiseNode).lift == 1.0f);
        CHECK(desk.NodeAt(kBandNode).lift == 0.0f);
        CHECK_FALSE(desk.hands.NodeCarried()); // several don't go on a wire
        desk.hands.LetGo();
        const std::vector<Wish> wishes = desk.hands.TakeWishes();
        REQUIRE(wishes.size() == 1);
        CHECK(std::get<MoveWish>(wishes[0]).nodes.size() == 2);
        CHECK(desk.PickedNodes().size() == 2); // it was no click
    }
    SECTION("by the same way")
    {
        desk.Drag(from, {from.x + 50.0f, from.y - 70.0f});
        const Vec3 went = desk.NodeAt(kNoiseNode).centre - noise;
        CHECK(went.x > 20.0f);
        CHECK(went.y < -20.0f);
        CHECK(desk.NodeAt(kOctavesNode).centre.x - octaves.x == Approx(went.x).margin(0.01));
        CHECK(desk.NodeAt(kOctavesNode).centre.y - octaves.y == Approx(went.y).margin(0.01));
        CHECK(desk.NodeAt(kBandNode).centre == band);
    }
    SECTION("but one that isn't picked goes alone")
    {
        const bool isAdding = GENERATE(false, true);
        const Pointer other = desk.TitleOf(kBandNode);
        desk.hands.PressLeft(other, 1, {.isAdding = isAdding});
        desk.Move({other.x + 30.0f, other.y - 40.0f});
        CHECK(desk.hands.NodeCarried());
        desk.hands.LetGo();
        CHECK(desk.PickedNodes().size() == (isAdding ? 2 : 1));
    }
    SECTION("and put back, they're all where they were")
    {
        desk.hands.PressLeft(from, 1);
        desk.hands.Move({from.x + 50.0f, from.y - 70.0f});
        desk.hands.GoUp();
        CHECK(desk.NodeAt(kNoiseNode).centre == noise);
        CHECK(desk.NodeAt(kOctavesNode).centre == octaves);
        CHECK(desk.hands.TakeWishes().empty());
        CHECK(desk.PickedNodes().size() == 2);
    }
}

TEST_CASE("3D graph: Esc puts back what's held, then unpicks, then goes out", "[graphview]")
{
    PickDesk desk(1);
    desk.Click(desk.TitleOf(1));
    desk.TurnAll(1);
    const Node& turned = desk.NodeAt(1);
    const Pointer side = desk.Seen(1, {-turned.half.x, turned.half.y * 0.8f, 0.0f});
    desk.hands.PressLeft(side, 1);
    desk.hands.Move({side.x + 60.0f, side.y});
    REQUIRE(desk.hands.NodeCarried());

    desk.hands.GoUp();
    CHECK_FALSE(desk.hands.NodeCarried());
    CHECK(desk.PickedNodes() == std::set{1});
    desk.hands.GoUp();
    CHECK(desk.PickedNodes().empty());
    CHECK(desk.hands.SideShown() == Side::Inputs);
    desk.hands.GoUp();
    CHECK(desk.hands.SideShown() == Side::Front);
    CHECK(desk.hands.LevelHere() == 1);
    desk.hands.GoUp();
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 0);

    // What's picked on another level isn't in the way.
    desk.Click(desk.TitleOf(kLandscapeNode));
    desk.hands.Open(1);
    desk.Wait(0.2f);
    desk.hands.GoUp();
    desk.Wait(0.2f);
    CHECK(desk.hands.LevelHere() == 0);
    CHECK(desk.PickedNodes() == std::set{kLandscapeNode});
}

TEST_CASE("3D graph: with Space a drag moves the view, from anywhere", "[graphview]")
{
    PickDesk desk;
    desk.Click(desk.TitleOf(kNoiseNode));
    const Pointer onBand = desk.TitleOf(kBandNode);
    const Pointer onPin = desk.Seen(Pin{kOctavesNode, 0, true});
    const Pointer from = GENERATE_COPY(kNowhere, onBand, onPin);
    const Vec3 band = desk.NodeAt(kBandNode).centre;
    const Pointer before = desk.TitleOf(kBandNode);

    desk.hands.PressLeft(from, 1, {.isPanning = true});
    desk.hands.Move({from.x + 80.0f, from.y + 30.0f});
    CHECK(desk.TitleOf(kBandNode).x == Approx(before.x + 80.0f).margin(0.1));
    desk.hands.LetGo();
    desk.hands.PressLeft(from, 1, {.isPanning = true}); // nor does a click pick or unpick
    desk.hands.LetGo();

    CHECK(desk.NodeAt(kBandNode).centre == band);
    CHECK(desk.PickedNodes() == std::set{kNoiseNode});
    CHECK(desk.hands.TakeWishes().empty());
}

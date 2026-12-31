// Picking several nodes and wires in the 3D graph, by clicks and with a box (graphview/Picks.hpp,
// BoxInHand.hpp), on the node prototype's demo graph.

#include "desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_all.hpp>

#include <algorithm>
#include <set>

using namespace gv::graphview;
using Catch::Approx;

namespace {

/// A corner of the window where there's nothing, on any level.
constexpr Pointer kNowhere{12.0f, 12.0f};

struct PickDesk : Desk {
    using Desk::Desk;

    /// What a node covers of the window, from its eight corners.
    auto Covers(int node) -> Rect
    {
        const Vec3 half = NodeAt(node).half;
        Rect box{1e9f, 1e9f, -1e9f, -1e9f};
        for (int corner = 0; corner < 8; ++corner)
        {
            const Pointer at = Seen(node, {(corner & 1) != 0 ? half.x : -half.x,
                                           (corner & 2) != 0 ? half.y : -half.y,
                                           (corner & 4) != 0 ? half.z : -half.z});
            box = {std::min(box.left, at.x), std::min(box.bottom, at.y), std::max(box.right, at.x),
                   std::max(box.top, at.y)};
        }
        return box;
    }

    auto NodesIn(const Rect& box) -> std::set<int>
    {
        std::set<int> found;
        for (int node = 0; node < static_cast<int>(LevelHere().nodes.size()); ++node)
        {
            const Rect covers = Covers(node);
            const bool isApart = covers.left > box.right || covers.right < box.left ||
                                 covers.bottom > box.top || covers.top < box.bottom;
            const std::string& id = NodeAt(node).id;
            if (!isApart && id != kInputsNode && id != kOutputsNode)
                found.insert(node);
        }
        return found;
    }

    /// Whether a press there starts a box.
    auto IsGround(Pointer at) -> bool
    {
        hands.PressLeft(at, 1);
        hands.Move({at.x + 20.0f, at.y + 20.0f});
        const bool isBox = hands.BoxSeen().has_value();
        hands.PutBack();
        return isBox;
    }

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

    void DragBox(Pointer from, Pointer to, const PressKeys& keys = {})
    {
        hands.PressLeft(from, 1, keys);
        hands.Move(to);
        hands.LetGo();
    }

    /// On the wire into a node, just before its pin.
    auto OnWireInto(const Pin& pin) const -> Pointer
    {
        const Pointer at = Seen(pin);
        return {at.x - 18.0f, at.y};
    }
};

} // namespace

TEST_CASE("3D graph: a box takes the nodes it touches, however they're seen", "[graphview]")
{
    const int level = GENERATE(0, 1);
    const float zoom = GENERATE(0.7f, 1.0f, 1.8f);
    const int quarters = GENERATE(0, 1);
    CAPTURE(level, zoom, quarters);
    PickDesk desk(level);
    desk.hands.Move({kWindowWide * 0.5f, kWindowTall * 0.5f});
    desk.hands.Zoom(zoom);
    desk.TurnAll(quarters);
    REQUIRE(desk.hands.LevelHere() == level);

    int boxes = 0;
    int full = 0;
    for (float x = 10.0f; x < kWindowWide; x += 170.0f)
    {
        for (float y = 10.0f; y < kWindowTall; y += 130.0f)
        {
            const Pointer from{x, y};
            if (!desk.IsGround(from))
                continue;
            for (const Pointer to :
                 {Pointer{x + 260.0f, y + 90.0f}, Pointer{x - 330.0f, y + 410.0f},
                  Pointer{x + 700.0f, y - 500.0f}})
            {
                CAPTURE(from.x, from.y, to.x, to.y);
                const std::set<int> expected =
                    desk.NodesIn({std::min(from.x, to.x), std::min(from.y, to.y),
                                  std::max(from.x, to.x), std::max(from.y, to.y)});
                desk.DragBox(from, to);
                CHECK(desk.PickedNodes() == expected);
                CHECK((expected.empty() || desk.hands.PicksSeen().wires.empty()));
                ++boxes;
                full += expected.size() > 1 ? 1 : 0;
            }
        }
    }
    CHECK(boxes > 20);
    CHECK(full > 1);
}

TEST_CASE("3D graph: a box with no nodes in it takes wires, and one for wires only those",
          "[graphview]")
{
    PickDesk desk;
    const Pin into{kOctavesNode, 0, true};
    const Pointer onWire = desk.OnWireInto(into);
    const Pointer above{onWire.x - 6.0f, onWire.y + 30.0f};
    const Pointer below{onWire.x + 4.0f, onWire.y - 12.0f};
    REQUIRE(desk.NodesIn({above.x, below.y, below.x, above.y}).empty());
    const std::vector<PinName> only{NameOf(desk.graph, 0, into)};

    desk.DragBox(above, below);
    CHECK(desk.hands.PicksSeen().wires == only);
    CHECK(desk.PickedNodes().empty());
    CHECK(desk.hands.WiresPicked().size() == 1);

    // The whole scene: its nodes, or all its wires.
    const Pointer corner{kWindowWide - 5.0f, kWindowTall - 60.0f};
    desk.DragBox(kNowhere, corner);
    CHECK(desk.PickedNodes().size() == desk.LevelHere().nodes.size());
    CHECK(desk.hands.WiresPicked().empty());
    desk.DragBox(kNowhere, corner, {.isForWires = true});
    CHECK(desk.PickedNodes().empty());
    CHECK(desk.hands.WiresPicked().size() == desk.LevelHere().wires.size());

    // Adding doesn't give up nodes for wires that are in the way, but asking for wires does.
    desk.Click(desk.TitleOf(kNoiseNode));
    desk.DragBox(above, below, {.isAdding = true});
    CHECK(desk.PickedNodes() == std::set{kNoiseNode});
    desk.DragBox(above, below, {.isAdding = true, .isForWires = true});
    CHECK(desk.PickedNodes().empty());
    CHECK(desk.hands.PicksSeen().wires == only);
}

TEST_CASE("3D graph: a box takes no node that it isn't for", "[graphview]")
{
    PickDesk desk;
    const Rect audio = desk.Covers(kAudioNode); // the first, with only an output
    const Pointer from{audio.left - 20.0f, audio.top + 20.0f};
    const Pointer to{audio.left + 20.0f, audio.bottom + 20.0f};
    desk.DragBox(from, to, {.isForWires = true}); // clear of its wire
    CHECK(desk.hands.PicksSeen().IsEmpty());
    desk.DragBox(from, to);
    CHECK(desk.PickedNodes() == std::set{kAudioNode});

    // A group's edge doesn't count, so the wires by it do.
    PickDesk inside(1);
    REQUIRE(inside.NodeAt(0).id == kInputsNode);
    const Rect edge = inside.Covers(0);
    inside.DragBox({edge.right + 34.0f, edge.bottom - 25.0f}, {edge.left + 9.0f, edge.top - 5.0f});
    CHECK(inside.PickedNodes().empty());
    CHECK_FALSE(inside.hands.WiresPicked().empty());
}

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

    // Boxes add too, and a node that's in both stays.
    desk.DragBox(kNowhere, {kWindowWide - 5.0f, kWindowTall - 60.0f}, {.isAdding = true});
    CHECK(desk.PickedNodes().size() == desk.LevelHere().nodes.size());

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

TEST_CASE("3D graph: a box stays round the same nodes while the view moves", "[graphview]")
{
    PickDesk desk;
    const Rect band = desk.Covers(kBandNode);
    const Pointer to{band.left + 20.0f, band.bottom + 20.0f};
    desk.hands.PressLeft(kNowhere, 1);
    desk.hands.Move(to);
    REQUIRE(desk.hands.BoxSeen());
    CHECK(desk.hands.BoxSeen()->left == Approx(kNowhere.x).margin(0.1));
    CHECK(desk.hands.BoxSeen()->top == Approx(to.y).margin(0.1));

    SECTION("scrolled")
    {
        desk.hands.Scroll(-60.0f, 0.0f);
        desk.hands.Step(0.0f);
        CHECK(desk.hands.BoxSeen()->left == Approx(kNowhere.x - 60.0f).margin(0.1));
        CHECK(desk.hands.BoxSeen()->right == Approx(to.x).margin(0.1)); // the hand's still there
    }
    SECTION("through a new frame")
    {
        const std::set<int> seen = desk.PickedNodes();
        CHECK(seen.contains(kBandNode));
        CHECK(desk.hands.PickedNames().empty()); // nothing is till it's let go
        desk.hands.Renew(desk.graph);
        CHECK(desk.PickedNodes() == seen);
        desk.hands.LetGo();
        CHECK(desk.PickedNodes() == seen);
        CHECK(desk.hands.PickedNames().size() == seen.size());
        CHECK_FALSE(desk.hands.BoxSeen());
    }
    SECTION("and goes when another level is looked at")
    {
        desk.view.Jump(LookAtLevel(desk.graph, desk.view, 1));
        desk.hands.Step(0.0f);
        CHECK_FALSE(desk.hands.BoxSeen());
        desk.hands.LetGo();
        CHECK(desk.PickedNodes().empty());
    }
}

TEST_CASE("3D graph: Esc puts back what's held, then unpicks, then goes out", "[graphview]")
{
    PickDesk desk(1);
    desk.Click(desk.TitleOf(1));
    desk.TurnAll(1);
    desk.hands.PressLeft(kNowhere, 1);
    desk.hands.Move({600.0f, 400.0f});

    desk.hands.GoUp();
    CHECK_FALSE(desk.hands.BoxSeen());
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

TEST_CASE("3D graph: nothing is asked for what's picked while something is held", "[graphview]")
{
    PickDesk desk;
    desk.Click(desk.TitleOf(kNoiseNode));
    desk.hands.PressLeft(desk.TitleOf(kNoiseNode), 1, {});
    desk.hands.AskForPicked(PickedAct::Delete);
    desk.hands.PickAllHere();
    CHECK(desk.hands.TakeWishes().empty());
    CHECK(desk.PickedNodes() == std::set{kNoiseNode});

    desk.hands.LetGo();
    desk.hands.AskForPicked(PickedAct::Delete);
    CHECK(desk.hands.TakeWishes().size() == 1);
}

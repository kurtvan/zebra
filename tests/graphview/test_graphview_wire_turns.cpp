// Turning the two nodes of a wire that's clicked, so its pins show (graphview/WireTurns.hpp), on
// the node prototype's demo graph: Noise goes into Octaves, and that into Landscape.

#include "desk.hpp"

#include "graphview/Timing.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators_all.hpp>

#include <algorithm>
#include <cmath>
#include <map>

using namespace gv::graphview;
using Catch::Approx;

namespace {

/// A corner of the window where there's nothing, on any level.
constexpr Pointer kNowhere{12.0f, 12.0f};

constexpr Pin kIntoOctaves{kOctavesNode, 0, true};

/// By node. The ones that aren't there show their fronts.
using Sides = std::map<int, Side>;

struct WireDesk : Desk {
    using Desk::Desk;

    auto WireInto(const Pin& pin) -> const Wire&
    {
        const int place = gv::graphview::WireInto(LevelHere(), pin);
        REQUIRE(place >= 0);
        return LevelHere().wires[static_cast<std::size_t>(place)];
    }

    /// The place in Level::wires of the one that goes from one node into the other.
    auto Between(int from, int to) -> int
    {
        const std::vector<Wire>& wires = LevelHere().wires;
        const auto found = std::ranges::find_if(
            wires, [&](const Wire& wire) { return wire.from == from && wire.to == to; });
        REQUIRE(found != wires.end());
        return static_cast<int>(found - wires.begin());
    }

    /// Where a click picks the wire into a pin, from wherever its ends are now.
    auto OnWireInto(const Pin& pin) -> Pointer
    {
        const PinName wanted = NameOf(graph, hands.LevelHere(), pin);
        const Wire& wire = WireInto(pin);
        const Pointer from = Seen(Pin{wire.from, wire.fromRow, false});
        const Pointer to = Seen(pin);
        for (float x = std::min(from.x, to.x) - 60.0f; x < std::max(from.x, to.x) + 60.0f;
             x += 4.0f)
        {
            for (float y = std::min(from.y, to.y) - 60.0f; y < std::max(from.y, to.y) + 60.0f;
                 y += 4.0f)
            {
                const auto found = hands.WireUnder({x, y});
                if (found && found->into == wanted)
                    return {x, y};
            }
        }
        FAIL("the wire can't be clicked");
        return {};
    }

    void Click(Pointer at, bool isAdding = false)
    {
        hands.PressLeft(at, 1, {.isAdding = isAdding});
        hands.LetGo();
        Wait(0.2f);
    }

    void ClickWireInto(const Pin& pin, bool isAdding = false)
    {
        Click(OnWireInto(pin), isAdding);
    }

    /// Picks every wire there is with a box.
    void BoxAllWires()
    {
        hands.PressLeft(kNowhere, 1, {.isForWires = true});
        hands.Move({kWindowWide - 5.0f, kWindowTall - 60.0f});
        hands.LetGo();
        Wait(0.2f);
    }

    /// That the nodes show these sides, and the rest `others`.
    void CheckSides(const Sides& sides, Side others = Side::Front)
    {
        const std::vector<Node>& nodes = LevelHere().nodes;
        for (int node = 0; node < static_cast<int>(nodes.size()); ++node)
        {
            CAPTURE(node);
            const auto own = sides.find(node);
            const Side wanted = own != sides.end() ? own->second : others;
            const float left = nodes[static_cast<std::size_t>(node)].turn -
                               static_cast<float>(wanted) * kQuarterTurn;
            CHECK(std::remainder(left, 4.0f * kQuarterTurn) == Approx(0.0f).margin(0.001));
        }
    }
};

const Sides kNoiseToOctaves{{kNoiseNode, Side::Outputs}, {kOctavesNode, Side::Inputs}};

} // namespace

TEST_CASE("3D graph: which sides of the nodes at wires' ends show", "[graphview]")
{
    WireDesk desk;
    const int first = desk.Between(kNoiseNode, kOctavesNode);
    const int second = desk.Between(kOctavesNode, kLandscapeNode);
    const int third = desk.Between(kBandNode, kLandscapeNode);
    const Level& level = desk.LevelHere();

    CHECK(SidesForWires(level, {}).empty());
    CHECK(SidesForWires(level, {first}) ==
          std::vector<NodeSide>{{kOctavesNode, Side::Inputs}, {kNoiseNode, Side::Outputs}});

    // Octaves is at the end of one and the start of the other: its inputs win, in any order.
    const std::vector<NodeSide> both{{kOctavesNode, Side::Inputs},
                                     {kLandscapeNode, Side::Inputs},
                                     {kNoiseNode, Side::Outputs}};
    CHECK(SidesForWires(level, {first, second}) == both);
    CHECK(std::ranges::is_permutation(SidesForWires(level, {second, first}), both));

    // Two into one node: it's there once.
    CHECK(SidesForWires(level, {second, third}) ==
          std::vector<NodeSide>{{kLandscapeNode, Side::Inputs},
                                {kOctavesNode, Side::Outputs},
                                {kBandNode, Side::Outputs}});
}

TEST_CASE("3D graph: a click on a wire turns its two nodes, and no others", "[graphview]")
{
    WireDesk desk;
    desk.ClickWireInto(kIntoOctaves);
    desk.CheckSides(kNoiseToOctaves);
    CHECK(desk.hands.SideShown() == Side::Front);
    CHECK(desk.hands.TakeWishes().empty()); // nothing in the show changes

    SECTION("until a click on nothing")
    {
        desk.Click(kNowhere);
        desk.CheckSides({});
    }
    SECTION("until Esc, which doesn't go anywhere")
    {
        desk.hands.GoUp();
        desk.Wait(0.2f);
        desk.CheckSides({});
        CHECK(desk.hands.LevelHere() == 0);
    }
    SECTION("until another node is picked")
    {
        desk.hands.Pick(NameOf(desk.graph, Picked{0, kContrastNode}));
        desk.Wait(0.2f);
        desk.CheckSides({});
    }
    SECTION("until another wire is clicked, which turns its own")
    {
        desk.ClickWireInto({kContrastNode, 0, true});
        desk.CheckSides({{kLandscapeNode, Side::Outputs}, {kContrastNode, Side::Inputs}});
    }
    SECTION("and with Shift, another wire's too")
    {
        desk.ClickWireInto({kContrastNode, 0, true}, true);
        desk.CheckSides({{kNoiseNode, Side::Outputs},
                         {kOctavesNode, Side::Inputs},
                         {kLandscapeNode, Side::Outputs},
                         {kContrastNode, Side::Inputs}});
    }
    SECTION("until a group is opened, and they stay so after it")
    {
        desk.hands.Open(1);
        desk.Wait(0.3f);
        CHECK(desk.graph.levels[0].nodes[kNoiseNode].turn == 0.0f);
        desk.hands.Open(0);
        desk.Wait(0.3f);
        desk.CheckSides({});
    }
}

TEST_CASE("3D graph: a wire's nodes turn the shorter way, in a few even steps", "[graphview]")
{
    WireDesk desk;
    const Pointer onWire = desk.OnWireInto(kIntoOctaves);
    desk.hands.PressLeft(onWire, 1);
    desk.hands.LetGo();

    desk.hands.Step(1.0f / 60.0f);
    const float step = desk.NodeAt(kOctavesNode).turn;
    CHECK(step > 0.0f);
    CHECK(step < 0.5f * kQuarterTurn);
    CHECK(desk.NodeAt(kNoiseNode).turn == Approx(-step));

    desk.hands.Step(1.0f / 60.0f);
    CHECK(desk.NodeAt(kOctavesNode).turn == Approx(2.0f * step));
    desk.Wait(kTurnSeconds);
    desk.CheckSides(kNoiseToOctaves);
}

TEST_CASE("3D graph: R turns every node while a wire is picked too", "[graphview]")
{
    WireDesk desk;
    SECTION("on from where the wire's are")
    {
        desk.ClickWireInto(kIntoOctaves);
        desk.TurnAll(1);
        desk.CheckSides({{kNoiseNode, Side::Front}, {kOctavesNode, Side::Back}}, Side::Inputs);

        desk.hands.GoUp(); // the wire's are like the others again
        desk.Wait(0.2f);
        desk.CheckSides({}, Side::Inputs);
    }
    SECTION("and a wire clicked after it shows its own pins")
    {
        const int quarters = GENERATE(1, 2, 3);
        desk.TurnAll(quarters);
        desk.ClickWireInto(kIntoOctaves);
        desk.CheckSides(kNoiseToOctaves, static_cast<Side>(quarters));
    }
}

TEST_CASE("3D graph: zooming out of a group brings its wire's nodes back", "[graphview]")
{
    WireDesk desk(1);
    const bool isAllTurned = GENERATE(false, true);
    desk.TurnAll(isAllTurned ? 1 : 0);

    const std::vector<Wire>& wires = desk.LevelHere().wires;
    const auto inside = std::ranges::find_if(wires, [&](const Wire& wire) {
        return !IsGroupEdge(desk.NodeAt(wire.from)) && !IsGroupEdge(desk.NodeAt(wire.to));
    });
    REQUIRE(inside != wires.end());
    desk.ClickWireInto({inside->to, inside->toRow, true});
    REQUIRE(desk.NodeAt(inside->from).turn != desk.NodeAt(inside->to).turn);

    for (int i = 0; i < 40; ++i) // all in one frame
        desk.hands.Zoom(1.0f / 1.1f);
    REQUIRE(desk.hands.LevelHere() == 0);
    desk.hands.Step(1.0f / 60.0f);

    CHECK(desk.hands.SideShown() == Side::Front);
    for (const Level& level : desk.graph.levels)
    {
        for (const Node& node : level.nodes)
            CHECK(node.turn == 0.0f);
    }
}

TEST_CASE("3D graph: Turn turns the nodes of every wire that's picked, and back", "[graphview]")
{
    WireDesk desk;
    desk.BoxAllWires();
    REQUIRE(desk.hands.WiresPicked().size() == desk.LevelHere().wires.size());
    desk.CheckSides({}); // a box doesn't

    desk.hands.AskForPicked(PickedAct::TurnEnds);
    desk.Wait(0.2f);
    desk.CheckSides({{kAudioNode, Side::Outputs}, {kNoiseNode, Side::Outputs}}, Side::Inputs);
    CHECK(desk.hands.TakeWishes().empty());

    desk.hands.AskForPicked(PickedAct::TurnEnds);
    desk.Wait(0.2f);
    desk.CheckSides({});
    CHECK(desk.hands.WiresPicked().size() == desk.LevelHere().wires.size());

    // Without a wire it does nothing, also not to the next one that a box takes.
    desk.Click(kNowhere);
    desk.hands.AskForPicked(PickedAct::TurnEnds);
    desk.BoxAllWires();
    desk.CheckSides({});
}

TEST_CASE("3D graph: a wire's nodes stay turned in the show's next graph", "[graphview]")
{
    WireDesk desk;
    desk.ClickWireInto(kIntoOctaves);
    Graph fresh = desk.graph;
    for (Node& node : fresh.levels[0].nodes)
        node.turn = 0.0f;

    SECTION("also with its nodes in other places")
    {
        std::vector<Node>& nodes = fresh.levels[0].nodes;
        std::swap(nodes[kNoiseNode], nodes[kContrastNode]);
        const auto swapped = [](int node) {
            return node == kNoiseNode ? kContrastNode : node == kContrastNode ? kNoiseNode : node;
        };
        for (Wire& wire : fresh.levels[0].wires)
        {
            wire.from = swapped(wire.from);
            wire.to = swapped(wire.to);
        }

        desk.hands.Renew(fresh);
        desk.CheckSides({{kContrastNode, Side::Outputs}, {kOctavesNode, Side::Inputs}});
    }
    SECTION("but not once the wire is gone")
    {
        std::erase_if(fresh.levels[0].wires,
                      [](const Wire& wire) { return wire.to == kOctavesNode; });
        desk.hands.Renew(fresh);
        desk.Wait(0.2f);
        desk.CheckSides({});
    }
    SECTION("and another node turns if the wire comes from there now")
    {
        for (Wire& wire : fresh.levels[0].wires)
        {
            if (wire.to == kOctavesNode)
                wire.from = kContrastNode;
        }
        desk.hands.Renew(fresh);
        desk.Wait(0.2f);
        desk.CheckSides({{kContrastNode, Side::Outputs}, {kOctavesNode, Side::Inputs}});
    }
}

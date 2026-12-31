// The 3D graph is made afresh every frame: what the user was doing has to survive that
// (Hands::Renew).

#include "graphview/Hands.hpp"
#include "graphview/LayOut.hpp"
#include "graphview/desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

namespace {

constexpr float kWide = 1440.0f;
constexpr float kTall = 900.0f;

auto NodeAt(std::string id, float x, float y, int inside = -1) -> Block
{
    return {.id = id, .title = std::move(id), .x = x, .y = y, .inside = inside};
}

/// "one" and the group "outer" with "inner" in it, which has "deep" in it.
auto Nested() -> SceneBlocks
{
    return {{{.blocks = {NodeAt("one", 0.0f, 0.0f), NodeAt("outer", 400.0f, 0.0f, 1)}},
             {.path = {"outer"},
              .name = "outer",
              .parent = 0,
              .blocks = {NodeAt("two", 0.0f, 0.0f), NodeAt("inner", 300.0f, 200.0f, 2)}},
             {.path = {"outer", "inner"},
              .name = "inner",
              .parent = 1,
              .blocks = {NodeAt("deep", 50.0f, 50.0f), NodeAt("deeper", 350.0f, 50.0f)}}}};
}

auto SliderCalled(const std::string& id) -> BlockRow
{
    return {.kind = BlockRow::Kind::Slider,
            .id = id,
            .name = id,
            .pin = BlockPin{id, Carries::Number},
            .setting = BlockSetting{.value = 0.5}};
}

/// `Nested`, looked at. Nobody carries out what the hands ask for.
struct Looking {
    SceneBlocks scene{Nested()};
    Graph graph{LayOut(scene)};
    View view{};
    Hands hands{graph, view};

    explicit Looking(int level = 0)
    {
        hands.SetWindow(kWide, kTall);
        view.Jump(LookAtLevel(graph, view, level));
        hands.Step(0.0f);
    }

    /// The next frame, with `scene` as it is by then.
    void Renew()
    {
        hands.Renew(LayOut(scene));
        hands.Step(0.0f);
    }

    auto Find(const std::string& id) const -> Picked
    {
        for (int level = 0; level < static_cast<int>(graph.levels.size()); ++level)
        {
            const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(level)].nodes;
            const auto found = std::ranges::find(nodes, id, &Node::id);
            if (found != nodes.end())
                return {level, static_cast<int>(found - nodes.begin())};
        }
        return {};
    }

    auto NodeCalled(const std::string& id) const -> const Node&
    {
        const Picked found = Find(id);
        REQUIRE(found.node >= 0);
        return graph.levels[static_cast<std::size_t>(found.level)]
            .nodes[static_cast<std::size_t>(found.node)];
    }

    /// Where a node's middle is in the window.
    auto Seen(const std::string& id) const -> Pointer
    {
        const Picked found = Find(id);
        for (const PlacedLevel& level : PlaceNodes(graph, view))
        {
            if (level.level != found.level)
                continue;

            const Mat4& body = level.nodes[static_cast<std::size_t>(found.node)].body;
            const Vec3 place = view.InWindow(PointAt(body, {}));
            return {(place.x + 1.0f) * 0.5f * kWide, (place.y + 1.0f) * 0.5f * kTall};
        }
        FAIL(id << " isn't in view");
        return {};
    }
};

} // namespace

TEST_CASE("3D graph: hands on a scene with no nodes, and in an emptied group", "[graphview]")
{
    Graph graph = LayOut({});

    View view;
    Hands hands(graph, view);
    hands.SetWindow(kWide, kTall);
    hands.ShowAll();
    hands.TurnAll(1);
    hands.PressLeft({700.0f, 400.0f}, 1);
    hands.LetGo();
    hands.Step(1.0f);
    CHECK(hands.PickedNode().node == -1);

    // Its last node can go while it's looked at.
    Looking looking(2);
    looking.scene.levels[2].blocks.clear();
    looking.Renew();
    CHECK(looking.hands.LevelHere() == 2);
}

TEST_CASE("3D graph: edits elsewhere leave what's looked at where it was", "[graphview]")
{
    Looking looking(2);
    looking.hands.PressLeft(looking.Seen("deep"), 1);
    looking.hands.LetGo();
    REQUIRE(looking.hands.PickedNode() == looking.Find("deep"));
    const Pointer before = looking.Seen("deep");

    // Nodes before it on every level, one of them a group, and its own group moved and resized.
    std::vector<BlockLevel>& levels = looking.scene.levels;
    levels[1].blocks.insert(levels[1].blocks.begin(), NodeAt("new", -3000.0f, 900.0f));
    levels[2].blocks.insert(levels[2].blocks.begin(), NodeAt("new", 900.0f, 700.0f));
    levels[0].blocks[1].x += 250.0f;
    levels[0].blocks.insert(levels[0].blocks.begin(), NodeAt("another", 0.0f, 900.0f, 1));
    for (Block& block : levels[1].blocks)
        block.inside += block.inside >= 0 ? 1 : 0;
    levels[0].blocks[2].inside = 2;
    levels[1].parent = 0;
    levels[2].parent = 2;
    levels.insert(levels.begin() + 1, {.path = {"another"}, .name = "another", .parent = 0});
    looking.Renew();

    REQUIRE(looking.Find("deep") == Picked{3, 1});
    CHECK(looking.hands.PickedNode() == looking.Find("deep"));
    CHECK(looking.hands.LevelHere() == 3);
    CHECK(looking.Seen("deep").x == Approx(before.x).margin(1.0));
    CHECK(looking.Seen("deep").y == Approx(before.y).margin(1.0));
}

TEST_CASE("3D graph: turned nodes stay turned from frame to frame", "[graphview]")
{
    Looking looking(1);
    looking.hands.PoseTurn(1.0f);
    std::swap(looking.scene.levels[1].blocks[0], looking.scene.levels[1].blocks[1]);
    looking.scene.levels[1].blocks.push_back(NodeAt("new", 0.0f, 500.0f));
    looking.Renew();
    CHECK(looking.hands.SideShown() == Side::Inputs);
    CHECK(looking.NodeCalled("two").turn == Approx(kQuarterTurn));
    CHECK(looking.NodeCalled("new").turn == Approx(kQuarterTurn));
    CHECK(looking.NodeCalled("one").turn == 0.0f);

    // Its group goes away, and the turn with it. The view goes to the level that was on.
    looking.scene = {{{.blocks = {NodeAt("one", 0.0f, 0.0f), NodeAt("outer", 400.0f, 0.0f)}}}};
    looking.Renew();
    CHECK(looking.hands.LevelHere() == 0);
    CHECK(looking.hands.SideShown() == Side::Front);
    CHECK(looking.NodeCalled("outer").turn == 0.0f);
}

TEST_CASE("3D graph: a node held turned by hand keeps its turn, or takes it along", "[graphview]")
{
    Looking looking;
    const Pointer on = looking.Seen("one");
    looking.hands.PressRight(on);
    looking.hands.Move({on.x + 80.0f, on.y});
    looking.hands.Step(0.0f);
    const float turn = looking.NodeCalled("one").turn;
    REQUIRE(turn != 0.0f);

    looking.scene.levels[0].blocks.insert(looking.scene.levels[0].blocks.begin(),
                                          NodeAt("new", 0.0f, 900.0f));
    looking.Renew();
    CHECK(looking.NodeCalled("one").turn == turn);
    CHECK(looking.NodeCalled("new").turn == 0.0f);

    std::erase_if(looking.scene.levels[0].blocks,
                  [](const Block& each) { return each.id == "one"; });
    looking.Renew();
    looking.scene.levels[0].blocks.push_back(NodeAt("one", 0.0f, 0.0f));
    looking.Renew();
    for (const Node& node : looking.graph.levels[0].nodes)
        CHECK(node.turn == 0.0f);
}

TEST_CASE("3D graph: a node in hand stays there through new frames, till it goes", "[graphview]")
{
    Looking looking;
    std::vector<Block>& blocks = looking.scene.levels[0].blocks;
    const Vec3 before = looking.NodeCalled("one").centre;
    const Look look = looking.view.Now();
    const Pointer on = looking.Seen("one");
    const auto carry = [&] {
        looking.hands.PressLeft(on, 1);
        looking.hands.Move({on.x + 100.0f, on.y - 40.0f});
    };

    carry();
    const Vec3 carried = looking.NodeCalled("one").centre;
    CHECK(carried.x > before.x + 20.0f);
    blocks.insert(blocks.begin(), NodeAt("before", 0.0f, 500.0f));
    looking.Renew();
    CHECK(looking.NodeCalled("one").centre.x == Approx(carried.x));
    CHECK(looking.NodeCalled("one").centre.y == Approx(carried.y));
    CHECK(looking.view.Now().at == look.at);

    SECTION("it's let go")
    {
        looking.hands.LetGo();
        const std::vector<Wish> wishes = looking.hands.TakeWishes();
        REQUIRE(wishes.size() == 1);
        const MoveWish& wish = std::get<MoveWish>(wishes[0]);
        CHECK(wish.nodes == std::vector{NodeName{{}, "one"}});
        CHECK(wish.across == std::round(wish.across)); // the show has whole points
        CHECK(wish.down == std::round(wish.down));
        CHECK(OnLevel({wish.across, 0.0f}).x == Approx(carried.x - before.x).margin(1.0));
        CHECK(OnLevel({0.0f, wish.down}).y == Approx(carried.y - before.y).margin(1.0));
    }
    SECTION("it goes")
    {
        blocks.erase(blocks.begin() + 1);
        looking.Renew();
        looking.hands.Move({on.x + 200.0f, on.y});
        looking.hands.LetGo();
        CHECK(looking.hands.TakeWishes().empty());
    }
    SECTION("it's put back")
    {
        looking.hands.PressRight(on);
        looking.hands.LetGo();
        CHECK(looking.NodeCalled("one").centre == before);
        CHECK(looking.hands.TakeWishes().empty());
    }
}

TEST_CASE("3D graph: zooming into a group in hand doesn't lose the view", "[graphview]")
{
    Looking looking;
    const Pointer on = looking.Seen("outer");
    looking.hands.PressLeft(on, 1);
    looking.hands.Move({on.x + 60.0f, on.y});
    looking.view.Jump(LookAtLevel(looking.graph, looking.view, 1));
    looking.hands.Step(0.0f);
    REQUIRE(looking.hands.LevelHere() == 1);
    const Pointer two = looking.Seen("two");

    const auto isStill = [&] {
        const Pointer now = looking.Seen("two");
        CHECK(now.x == Approx(two.x).margin(0.5));
        CHECK(now.y == Approx(two.y).margin(0.5));
    };
    looking.Renew();
    isStill();
    looking.hands.LetGo();
    CHECK(looking.hands.TakeWishes().size() == 1);
    isStill();
}

namespace {

/// `Nested` with a slider in "deep", held a little way along.
struct Sliding : Looking {
    std::vector<BlockRow>& rows{scene.levels[2].blocks[0].rows};
    Pointer at{};

    Sliding()
        : Looking(2)
    {
        rows = {SliderCalled("rate")};
        Renew();
        at = OnSlider(0);
        hands.PressLeft(at, 1);
        hands.Move({at.x + 20.0f, at.y});
        REQUIRE(hands.TakeWishes().size() == 1);
    }

    /// The left end of the slider on this row of "deep", clear of its pin.
    auto OnSlider(int row) const -> Pointer
    {
        const Node& deep = NodeCalled("deep");
        const Rect groove = GrooveOf(deep, row);
        const PlacedLevel level = LevelInHand(PlaceNodes(graph, view));
        const Mat4& body = level.nodes[static_cast<std::size_t>(Find("deep").node)].body;
        const Vec3 place =
            view.InWindow(PointAt(body, {groove.left + 9.0f, groove.bottom, deep.half.z}));
        return {(place.x + 1.0f) * 0.5f * kWide, (place.y + 1.0f) * 0.5f * kTall};
    }
};

auto EndsDrag(const std::vector<Wish>& wishes) -> bool
{
    return wishes.size() == 1 && std::holds_alternative<EndDrag>(wishes[0]);
}

} // namespace

TEST_CASE("3D graph: a slider drag goes on through new frames, wherever its row is", "[graphview]")
{
    Sliding sliding;
    for (int frame = 0; frame < 50; ++frame)
    {
        // Another node before it, a row over it and a wire that comes and goes.
        const bool isOdd = frame % 2 == 1;
        std::vector<Block>& blocks = sliding.scene.levels[2].blocks;
        BlockRow rate = SliderCalled("rate");
        if (isOdd)
        {
            rate.pin->wires = 1;
            rate.setting->now = 0.02 * frame;
            rate.setting->amount = 0.5f;
        }
        const std::vector<BlockRow> alone{rate};
        const std::vector<BlockRow> under{SliderCalled("over"), rate};
        blocks.clear();
        if (isOdd)
            blocks.push_back(NodeAt("before", 50.0f, 400.0f));
        blocks.push_back(NodeAt("deep", 50.0f, 50.0f));
        blocks.back().rows = isOdd ? under : alone;
        sliding.Renew();
        CHECK(sliding.hands.TakeWishes().empty()); // the hand is still

        sliding.hands.Move({sliding.at.x + 21.0f + static_cast<float>(frame), sliding.at.y});
        const std::vector<Wish> wishes = sliding.hands.TakeWishes();
        REQUIRE(wishes.size() == 1);
        const SliderName rateInDeep{{{"outer", "inner"}, "deep"}, "rate", false};
        CHECK(std::get<SlideWish>(wishes[0]).slider == rateInDeep);
    }
    sliding.hands.LetGo();
    CHECK(EndsDrag(sliding.hands.TakeWishes()));
}

TEST_CASE("3D graph: a slider that goes, or becomes a wire's number, ends its drag", "[graphview]")
{
    Sliding sliding;
    const int gone = GENERATE(0, 1, 2, 3, 4);
    CAPTURE(gone);
    if (gone == 0)
        sliding.scene.levels[2].blocks.erase(sliding.scene.levels[2].blocks.begin());
    if (gone == 1)
        sliding.scene.levels.resize(1), sliding.scene.levels[0].blocks[1].inside = -1;
    if (gone == 2)
        sliding.rows = {SliderCalled("another")};
    if (gone == 3)
        sliding.rows[0].pin->wires = 1; // with no amount: the number is the setting
    if (gone == 4)
        sliding.scene.levels[2].blocks[0].isCollapsed = true;
    sliding.Renew();
    CHECK(EndsDrag(sliding.hands.TakeWishes()));

    sliding.hands.Move({sliding.at.x + 60.0f, sliding.at.y});
    sliding.hands.LetGo();
    CHECK(sliding.hands.TakeWishes().empty());
    CHECK_FALSE(sliding.hands.Typing());
}

TEST_CASE("3D graph: a right press lets go of the slider that's being dragged", "[graphview]")
{
    Sliding sliding;
    sliding.hands.PressRight(sliding.at);
    CHECK(EndsDrag(sliding.hands.TakeWishes()));
    sliding.hands.Move({sliding.at.x + 60.0f, sliding.at.y});
    sliding.hands.LetGo();
    CHECK(sliding.hands.TakeWishes().empty());
}

TEST_CASE("3D graph: a wire in hand goes on through new frames, till its pin goes", "[graphview]")
{
    Looking looking;
    std::vector<Block>& blocks = looking.scene.levels[0].blocks;
    blocks[0].rows = {{.kind = BlockRow::Kind::Output, .pin = BlockPin{"out", Carries::Number}}};
    blocks[1].rows = {SliderCalled("over"), SliderCalled("rate")};
    looking.Renew();
    const Pin rate{1, 1, true};
    const auto rateHere = [&] {
        const PlacedLevel placed = LevelInHand(PlaceNodes(looking.graph, looking.view));
        const Vec3 at = PlaceOf(SeeLevel(looking.graph, placed, looking.view), rate);
        const Vec3 seen = looking.view.InWindow(PointAt(placed.frame, at));
        return Pointer{(seen.x + 1.0f) * 0.5f * kWide, (seen.y + 1.0f) * 0.5f * kTall};
    };

    const bool isPickedUp = GENERATE(false, true);
    if (isPickedUp)
    {
        looking.scene.levels[0].wires = {{{"one", "out"}, {"outer", "rate"}}};
        looking.Renew();
        looking.hands.PressLeft(rateHere(), 1);
    }
    else
    {
        looking.hands.PoseWire(0, -1, {700.0f, 800.0f});
    }
    REQUIRE(looking.hands.WireHeld());

    // Another node before them: every place in the graph is another.
    blocks.insert(blocks.begin(), NodeAt("before", 0.0f, 500.0f));
    looking.Renew();
    REQUIRE(looking.hands.WireHeld());
    CHECK(looking.hands.WireHeld()->fixed == Pin{1, -1, false});
    CHECK(looking.hands.WireHeld()->lifted == (isPickedUp ? 0 : -1));

    if (isPickedUp)
        looking.scene.levels[0].wires.clear();
    else
        blocks.erase(blocks.begin() + 1);
    looking.Renew();
    CHECK_FALSE(looking.hands.WireHeld());
    looking.hands.LetGo();
    CHECK(looking.hands.TakeWishes().empty());
}

TEST_CASE("3D graph: a wire asks by its pins' own names, inside a group too", "[graphview]")
{
    Desk desk(1);
    const Level& inside = desk.LevelHere();
    REQUIRE(inside.nodes[0].id == kInputsNode);
    const PinName first = NameOf(desk.graph, 1, {0, 0, false});
    CHECK(first.node == NodeName{{"Landscape"}, kInputsNode});
    CHECK(first.pin == inside.nodes[0].rows[0].id);

    REQUIRE_FALSE(inside.wires.empty());
    const Wire& wire = inside.wires[0];
    const WireInHand held = TakeWire(inside, 1, {wire.to, wire.toRow, true});
    CHECK(held.lifted == 0);
    CHECK_FALSE(WishFor(desk.graph, held, Pin{wire.to, wire.toRow, true})); // back where it was
    const auto unplug = WishFor(desk.graph, held, std::nullopt);
    REQUIRE(unplug);
    CHECK(std::get<RewireWish>(*unplug).was == NameOf(desk.graph, 1, {wire.to, wire.toRow, true}));
    CHECK_FALSE(std::get<RewireWish>(*unplug).to);
}

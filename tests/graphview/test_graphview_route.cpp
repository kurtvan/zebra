// The ways the 3D graph's wires take (src/graphview/): from pin to pin, at right
// angles, round nodes and clear of each other.

#include "graphview/WireRoutes.hpp"
#include "graphview/desk.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gv::graphview;
using Catch::Approx;

TEST_CASE("3D graph: a square wire only turns at right angles, and ends on its pins", "[graphview]")
{
    const Vec3 start{0.0f, 0.0f, kWirePlane};
    const Vec3 end = GENERATE(Vec3{300.0f, 80.0f, kWirePlane}, Vec3{40.0f, -90.0f, kWirePlane},
                              Vec3{-200.0f, 120.0f, kWirePlane});
    const WireEnds wire{.start = start,
                        .end = end,
                        .leaves = start.x + 26.0f,
                        .arrives = end.x - 26.0f};

    const Way way = RouteWires({wire}, {}).front();
    CHECK(way.front() == start);
    CHECK(way.back() == end);
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const Vec3 step = way[i] - way[i - 1];
        CHECK((step.x == 0.0f || step.y == 0.0f));
    }

    // Out to the right, and in from the left.
    CHECK(way[1].x > start.x);
    CHECK(way[way.size() - 2].x < end.x);
    const std::vector<Piece> pieces = PiecesOf(way, wire, {0.0f, 0.0f, 1.0f});
    CHECK(PlaceAlong(pieces, 0.0f) == start);
    CHECK(Length(PlaceAlong(pieces, 1.0f) - end) == Approx(0.0f).margin(0.01));
}

TEST_CASE("3D graph: a square wire goes round a node in its way", "[graphview]")
{
    const Rect inTheWay{100.0f, -50.0f, 200.0f, 50.0f};
    const WireEnds wire{.start = {},
                        .end = {300.0f, 0.0f, 0.0f},
                        .leaves = 26.0f,
                        .arrives = 274.0f};

    const Way way = RouteWires({wire}, {inTheWay}).front();
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const bool isAcrossIt = std::min(way[i - 1].x, way[i].x) < inTheWay.right &&
                                std::max(way[i - 1].x, way[i].x) > inTheWay.left;
        const bool isLevelWithIt = std::min(way[i - 1].y, way[i].y) < inTheWay.top &&
                                   std::max(way[i - 1].y, way[i].y) > inTheWay.bottom;
        CHECK_FALSE((isAcrossIt && isLevelWithIt));
    }
}

TEST_CASE("3D graph: two square wires side by side keep apart", "[graphview]")
{
    const WireEnds down{.start = {},
                        .end = {300.0f, -200.0f, 0.0f},
                        .leaves = 26.0f,
                        .arrives = 274.0f};
    const WireEnds up{.start = {0.0f, -300.0f, 0.0f},
                      .end = {300.0f, -100.0f, 0.0f},
                      .leaves = 26.0f,
                      .arrives = 274.0f};

    const std::vector<Way> ways = RouteWires({down, up}, {});
    REQUIRE(ways[0].size() == 4);
    REQUIRE(ways[1].size() == 4);
    CHECK(std::abs(ways[0][1].x - ways[1][1].x) > 8.0f);
}

TEST_CASE("3D graph: every pin is halfway through its node's depth", "[graphview]")
{
    const int level = GENERATE(0, 1, 2);
    Desk desk(level);
    const Level& shown = desk.LevelHere();
    for (int node = 0; node < static_cast<int>(shown.nodes.size()); ++node)
    {
        const Node& on = shown.nodes[static_cast<std::size_t>(node)];
        for (const Pin& pin : PinsOf(shown, node))
        {
            const Vec3 place = pin.isInput ? InputPin(on, pin.row) : OutputPin(on, pin.row);
            CHECK(place.z == 0.0f);
            CHECK(std::abs(place.x) - kPinHalf == on.half.x); // it stands on the side
        }
    }

    // So looked at straight on, they're centred across the side in view.
    desk.TurnAll(1);
    for (int node = 0; node < static_cast<int>(shown.nodes.size()); ++node)
        for (const Pin& pin : PinsOf(shown, node))
            CHECK(desk.Seen(pin).x == Approx(desk.Seen(node, {}).x).margin(0.05));
}

TEST_CASE("3D graph: wires stay on their pins and at right angles while nodes turn", "[graphview]")
{
    const int level = GENERATE(0, 1, 2);
    const float quarters = GENERATE(0.0f, 0.3f, 0.5f, 0.9f, 1.0f, 1.6f, 2.0f, 3.0f);
    Desk desk(level);
    desk.hands.PoseTurn(quarters);
    const PlacedLevel placed = desk.PlacedHere();
    const SeenLevel seen = SeeLevel(desk.graph, placed, desk.view);
    std::vector<Rect> covers;
    for (const PlacedNode& node : placed.nodes)
        covers.push_back(CoverOf(seen, node.node));
    std::vector<WireEnds> ends;
    for (const Wire& wire : seen.level.wires)
        ends.push_back(EndsOf(seen, wire, covers));
    const std::vector<Way> ways = RouteWires(ends, covers);

    for (std::size_t i = 0; i < ways.size(); ++i)
    {
        const Wire& wire = seen.level.wires[i];
        const std::vector<Piece> pieces = PiecesOf(ways[i], ends[i], seen.toward);
        const Vec3 output = EndOf(seen, {wire.from, wire.fromRow, false});
        const Vec3 input = EndOf(seen, {wire.to, wire.toRow, true});
        CHECK(Length(pieces.front().from - output) == Approx(0.0f).margin(0.1));
        CHECK(Length(pieces.back().to - input) == Approx(0.0f).margin(0.1));

        // As they look in the window, whatever their depth.
        for (std::size_t j = 0; j < pieces.size(); ++j)
        {
            const Pointer from = desk.InWindow(PointAt(placed.frame, pieces[j].from));
            const Pointer to = desk.InWindow(PointAt(placed.frame, pieces[j].to));
            CHECK(std::min(std::abs(from.x - to.x), std::abs(from.y - to.y)) < 0.1f);
            if (j == 0)
                continue;

            const Pointer before = desk.InWindow(PointAt(placed.frame, pieces[j - 1].to));
            CHECK(std::hypot(from.x - before.x, from.y - before.y) < 0.1f);
        }
    }
}

TEST_CASE("3D graph: from the back, wires leave and arrive on the pins' own side", "[graphview]")
{
    Desk desk;
    desk.TurnAll(2);
    const PlacedLevel placed = desk.PlacedHere();
    const SeenLevel seen = SeeLevel(desk.graph, placed, desk.view);
    std::vector<Rect> covers;
    for (const PlacedNode& node : placed.nodes)
        covers.push_back(CoverOf(seen, node.node));

    for (const Wire& wire : seen.level.wires)
    {
        const Way way = RouteWires({EndsOf(seen, wire, covers)}, covers).front();
        CHECK(way[1].x < way.front().x);
        CHECK(way[way.size() - 2].x > way.back().x);
    }
}

TEST_CASE("3D graph: wires that go round the same nodes keep apart", "[graphview]")
{
    Desk desk(1);
    desk.TurnAll(2);
    const PlacedLevel placed = desk.PlacedHere();
    const SeenLevel seen = SeeLevel(desk.graph, placed, desk.view);
    std::vector<Rect> covers;
    for (const PlacedNode& node : placed.nodes)
        covers.push_back(CoverOf(seen, node.node));
    std::vector<WireEnds> ends;
    for (const Wire& wire : seen.level.wires)
        ends.push_back(EndsOf(seen, wire, covers));
    const std::vector<Way> ways = RouteWires(ends, covers);

    // Whether two pieces lie along each other, closer than can be told apart.
    const auto isAlong = [](const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d) {
        constexpr float kApart = 8.0f;
        const bool areUpright = a.x == b.x && c.x == d.x;
        const bool areLevel = a.y == b.y && c.y == d.y;
        const bool overlapUp = std::max(std::min(a.y, b.y), std::min(c.y, d.y)) <
                               std::min(std::max(a.y, b.y), std::max(c.y, d.y));
        const bool overlapAcross = std::max(std::min(a.x, b.x), std::min(c.x, d.x)) <
                                   std::min(std::max(a.x, b.x), std::max(c.x, d.x));
        return (areUpright && overlapUp && std::abs(a.x - c.x) < kApart) ||
               (areLevel && overlapAcross && std::abs(a.y - c.y) < kApart);
    };
    for (std::size_t i = 0; i < ways.size(); ++i)
        for (std::size_t j = i + 1; j < ways.size(); ++j)
            for (std::size_t m = 1; m < ways[i].size(); ++m)
                for (std::size_t n = 1; n < ways[j].size(); ++n)
                    CHECK_FALSE(isAlong(ways[i][m - 1], ways[i][m], ways[j][n - 1], ways[j][n]));
}

TEST_CASE("3D graph: a pin's name is on the side it sticks out to", "[graphview]")
{
    const float quarters = GENERATE(0.7f, 1.0f, 1.3f, 2.7f, 3.0f, 3.3f);
    Desk desk;
    desk.hands.PoseTurn(quarters);
    const PlacedLevel placed = desk.PlacedHere();
    const SeenLevel seen = SeeLevel(desk.graph, placed, desk.view);
    const float middle = desk.NodeAt(kLandscapeNode).centre.x;
    const std::vector<Tag> tags = TagsOf(seen, kLandscapeNode);
    REQUIRE_FALSE(tags.empty());
    for (const Tag& tag : tags)
    {
        const float out = EndOf(seen, tag.pin).x - middle;
        if (std::abs(out) > 1.0f)
            CHECK((tag.box.left > middle) == (out > 0.0f));
    }
}

TEST_CASE("3D graph: wires stay put under a node that's carried over them", "[graphview]")
{
    const WireEnds passing{.start = {},
                           .end = {600.0f, 0.0f, 0.0f},
                           .leaves = 26.0f,
                           .arrives = 574.0f};
    const WireEnds own{.start = {300.0f, 0.0f, 0.0f}, // back past its own node
                       .end = {0.0f, 20.0f, 0.0f},
                       .leaves = 326.0f,
                       .arrives = -26.0f,
                       .from = 0};
    const Rect carried{200.0f, -50.0f, 300.0f, 50.0f};
    const Rect standing{400.0f, 60.0f, 500.0f, 260.0f};
    const std::vector<Rect> nodes{carried, standing};

    CHECK(RouteUnder({passing}, nodes, {0}) == RouteWires({passing}, {standing}));
    CHECK_FALSE(RouteUnder({passing}, nodes, {}) == RouteUnder({passing}, nodes, {0}));

    const std::vector<Way> ways = RouteUnder({passing, own}, nodes, {0});
    CHECK(ways[0] == RouteWires({passing}, {standing}).front());
    CHECK(ways[1] == RouteWires({own}, nodes).front());
    CHECK_FALSE(ways[1] == RouteWires({own}, {standing}).front());
}

TEST_CASE("3D graph: the wires through a box, the nearest to its middle first", "[graphview]")
{
    const auto levelAt = [](float height) {
        return Way{{0.0f, height, 0.0f}, {100.0f, height, 0.0f}, {100.0f, height, 0.0f}};
    };
    const WireRoutes routes{.ways = {levelAt(30.0f), levelAt(-10.0f), levelAt(60.0f)}};

    CHECK(WiresThrough(routes, {40.0f, -40.0f, 60.0f, 40.0f}) == std::vector<int>{1, 0});
    CHECK(WiresThrough(routes, {110.0f, -40.0f, 160.0f, 40.0f}).empty()); // past their ends
    CHECK(WiresThrough(routes, {40.0f, -8.0f, 60.0f, 28.0f}).empty());    // between two
}

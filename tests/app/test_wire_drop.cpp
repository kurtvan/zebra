// Which wires a node's box is over, and how the wires run while it's carried (app/WireDrop.hpp).

#include "app/WireDrop.hpp"

#include <catch2/catch_test_macros.hpp>

using gv::app::RouteUnderCarried;
using gv::app::RouteWires;
using gv::app::WireBox;
using gv::app::WireEnds;
using gv::app::WiresToTry;

namespace {

const std::vector<std::vector<ImVec2>> kLines{
    {{0.f, 90.f}, {300.f, 90.f}},                            // near the box's bottom
    {{0.f, 55.f}, {300.f, 55.f}},                            // through its middle
    {{0.f, 200.f}, {300.f, 200.f}},                          // clear of it
    {{0.f, 0.f}, {50.f, 0.f}, {50.f, 200.f}, {90.f, 200.f}}, // round it
    {{170.f, 0.f}, {170.f, 200.f}},                          // upright, right of its middle
};

const WireBox kBox{{100.f, 10.f}, {200.f, 100.f}};

/// The points of `lines` as numbers, for comparing (ImVec2 has no ==).
auto Points(const std::vector<std::vector<ImVec2>>& lines) -> std::vector<float>
{
    std::vector<float> points;

    for (const auto& line : lines)
    {
        for (const ImVec2& point : line)
            points.insert(points.end(), {point.x, point.y});
    }
    return points;
}

} // namespace

TEST_CASE("the wires under a node, nearest its middle first")
{
    CHECK(WiresToTry(kBox, kLines, false) == std::vector<size_t>{1, 4, 0});
}

TEST_CASE("holding Cmd wires nothing")
{
    CHECK(WiresToTry(kBox, kLines, true).empty());
}

TEST_CASE("a carried node doesn't push other wires out of its way")
{
    // Two nodes, a wire between them, and a third carried onto it.
    const WireBox from{{0.f, 0.f}, {100.f, 100.f}};
    const WireBox to{{500.f, 0.f}, {600.f, 100.f}};
    const WireBox carried{{250.f, 20.f}, {350.f, 80.f}};
    const std::vector<WireEnds> ends{{{94.f, 50.f}, {506.f, 50.f}, 0, 2}};

    const auto under = RouteUnderCarried({from, carried, to}, ends, 1);

    REQUIRE(under.size() == 1);
    CHECK(WiresToTry(carried, under, false) == std::vector<size_t>{0});
    CHECK(WiresToTry(carried, RouteWires({from, carried, to}, {ends[0]}), false).empty());
}

TEST_CASE("a carried node's own wires still go round it")
{
    const WireBox from{{0.f, 0.f}, {100.f, 100.f}};
    const WireBox carried{{250.f, 20.f}, {350.f, 80.f}};
    const std::vector<WireEnds> ends{{{94.f, 50.f}, {256.f, 50.f}, 0, 1}};

    const auto under = RouteUnderCarried({from, carried}, ends, 1);

    CHECK(Points(under) == Points(RouteWires({from, carried}, ends)));
}

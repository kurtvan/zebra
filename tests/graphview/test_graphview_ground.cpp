// Where a new node goes (graphview/Ground.hpp): the ground that's right-clicked, and the nearest
// place with room.

#include "desk.hpp"

#include "graphview/Ground.hpp"
#include "graphview/Trail.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using namespace gv::graphview;
using Catch::Approx;

namespace {

void CheckWay(Vec3 way, float across, float up)
{
    CHECK(way.x == Approx(across));
    CHECK(way.y == Approx(up));
}

} // namespace

TEST_CASE("3D graph: a new node goes the shortest way to where there's room", "[graphview]")
{
    const Rect box{0.0f, 0.0f, 100.0f, 50.0f};

    SECTION("where it is, if that's clear")
    {
        CheckWay(WayToClear({box}, {}), 0.0f, 0.0f);
        CheckWay(WayToClear({box}, {{124.0f, 0.0f, 200.0f, 50.0f}}), 0.0f, 0.0f);
    }
    SECTION("beside one that's in the way, not touching it")
    {
        CheckWay(WayToClear({box}, {{90.0f, -500.0f, 200.0f, 500.0f}}), -34.0f, 0.0f);
        CheckWay(WayToClear({box}, {{110.0f, -500.0f, 200.0f, 500.0f}}), -14.0f, 0.0f);
        CheckWay(WayToClear({box}, {{-500.0f, 30.0f, 500.0f, 500.0f}}), 0.0f, -44.0f);
    }
    SECTION("into the corner between two")
    {
        const Rect rightOfIt{90.0f, -500.0f, 200.0f, 500.0f};
        const Rect overIt{-500.0f, 30.0f, 80.0f, 500.0f};
        CheckWay(WayToClear({box}, {rightOfIt, overIt}), -34.0f, -44.0f);
    }
    SECTION("past one that would be in the way next")
    {
        const Rect onIt{40.0f, -500.0f, 200.0f, 500.0f};
        const Rect beside{-150.0f, -500.0f, -20.0f, 500.0f};
        CheckWay(WayToClear({box}, {onIt, beside}), 224.0f, 0.0f);
    }
    SECTION("all of what's new together")
    {
        const Rect second{-300.0f, 0.0f, -200.0f, 50.0f};
        const Rect onSecond{-210.0f, -500.0f, -205.0f, 500.0f};
        const Vec3 way = WayToClear({box, second}, {onSecond});
        CheckWay(way, -34.0f, 0.0f);
    }
}

TEST_CASE("3D graph: only a right-click on the ground, without a drag, is for adding",
          "[graphview]")
{
    Desk desk;
    const auto rightClick = [&](Pointer from, Pointer to) {
        desk.hands.PressRight(from);
        desk.hands.Move(to);
        desk.hands.LetGo();
        return desk.hands.TakeGroundClick();
    };
    const Pointer ground{30.0f, 450.0f};

    const auto clicked = rightClick(ground, {ground.x + 3.0f, ground.y});
    REQUIRE(clicked);
    CHECK(clicked->path.empty());
    CHECK_FALSE(desk.hands.TakeGroundClick()); // once

    CHECK_FALSE(rightClick(ground, {ground.x + 60.0f, ground.y}));
    CHECK_FALSE(rightClick(desk.Seen(kNoiseNode, {}), desk.Seen(kNoiseNode, {})));

    const Rect button = TurnButton(kWindowWide);
    const Pointer onButton{button.left + 5.0f, button.bottom + 5.0f};
    CHECK_FALSE(rightClick(onButton, onButton));

    // There and back is a drag too, and so is what a menu or Esc puts back.
    desk.hands.PressRight(ground);
    desk.hands.Move({ground.x + 60.0f, ground.y});
    desk.hands.Move(ground);
    desk.hands.LetGo();
    CHECK_FALSE(desk.hands.TakeGroundClick());
    desk.hands.PressRight(ground);
    desk.hands.PutBack();
    desk.hands.LetGo();
    CHECK_FALSE(desk.hands.TakeGroundClick());
}

// Look at's maths (scene3d/Aim.hpp): a level view turned towards a target, without flipping
// overhead.

#include "scene3d/Aim.hpp"
#include "scene3d/Geometry.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>

using Catch::Approx;
using namespace gv;
using scene3d::Aim;
using scene3d::AimAt;
using scene3d::AimMemory;
using scene3d::Facing;
using scene3d::WorldPoint;

namespace {

constexpr double kFrame = 1.0 / 60.0;

/// How far off the middle of the view `toTarget` is, in degrees.
auto DegreesOff(Facing facing, const WorldPoint& toTarget) -> double
{
    const auto forward = scene3d::Forward({.turn = facing.turn, .tilt = facing.tilt});
    double along = 0.0, length = 0.0;

    for (size_t axis = 0; axis < 3; ++axis)
    {
        along += forward[axis] * toTarget[axis];
        length += toTarget[axis] * toTarget[axis];
    }
    return std::acos(std::min(along / std::sqrt(length), 1.0)) * 180.0 / std::numbers::pi;
}

/// The most the picture's level "right" turns between two frames, in degrees.
auto TurnBetween(Facing a, Facing b) -> double
{
    return std::abs(std::remainder(b.turn - a.turn, 360.0f));
}

} // namespace

TEST_CASE("aim: faces the target exactly from any side", "[scene3d]")
{
    for (const WorldPoint& to : {WorldPoint{0, 0, -5}, {5, 0, 0}, {-3, 2, 4}, {1, -7, 1}})
        CHECK(DegreesOff(AimAt({}, to, 1.0f, kFrame, {}).facing, to) < 0.05);

    // As far as a long flight goes.
    const WorldPoint far{3.0e6, 1.0, -4.0e6};
    CHECK(DegreesOff(AimAt({}, far, 1.0f, kFrame, {}).facing, far) < 0.05);
}

TEST_CASE("aim: amount goes from the view's own facing to the target, the short way, evenly",
          "[scene3d]")
{
    const Facing own{170.0f, 10.0f};
    const WorldPoint to{-std::sin(0.1745329), 0.0, std::cos(0.1745329)}; // turn -170

    const Facing none = AimAt(own, to, 0.0f, kFrame, {}).facing;
    CHECK(none.turn == own.turn);
    CHECK(none.tilt == own.tilt);

    const Facing half = AimAt(own, to, 0.5f, kFrame, {}).facing;
    CHECK(std::remainder(half.turn - 180.0f, 360.0f) == Approx(0.0f).margin(0.01));
    CHECK(half.tilt == Approx(5.0f).margin(0.01));
}

TEST_CASE("aim: a target passing right overhead brings the view round gradually", "[scene3d]")
{
    Aim aim = AimAt({}, {0.0, 3.0, -4.0}, 1.0f, kFrame, {});
    double mostInAFrame = 0.0;

    // From ahead, over the top, to behind: 4 units a second.
    for (int frame = 1; frame <= 180; ++frame)
    {
        const WorldPoint to{0.0, 3.0, -4.0 + frame * 4.0 * kFrame};
        const Aim next = AimAt({}, to, 1.0f, kFrame, aim.memory);
        mostInAFrame = std::max(mostInAFrame, TurnBetween(aim.facing, next.facing));
        aim = next;
    }
    CHECK(mostInAFrame <= 2.0 * scene3d::kAimSwingDegreesPerSecond * kFrame + 0.01);
    CHECK(DegreesOff(aim.facing, {0.0, 3.0, 8.0}) < 0.05); // and it has come round
}

TEST_CASE("aim: hovering over the target with a little jitter, the turn holds still", "[scene3d]")
{
    Aim aim = AimAt({30.0f, 0.0f}, {0.0, -10.0, 0.0}, 1.0f, kFrame, {});
    CHECK(aim.facing.turn == 30.0f);
    CHECK(aim.facing.tilt == Approx(-90.0f));

    for (int frame = 0; frame < 60; ++frame)
    {
        const double jitter = frame % 2 == 0 ? 0.01 : -0.01;
        aim = AimAt({30.0f, 0.0f}, {jitter, -10.0, -jitter}, 1.0f, kFrame, aim.memory);
        CHECK(aim.facing.turn == 30.0f);
    }
}

TEST_CASE("aim: sitting on the target, the view keeps its own facing and its memory", "[scene3d]")
{
    const AimMemory before{.turn = 70.0f, .isSwinging = true};
    const Aim aim = AimAt({30.0f, 10.0f, 5.0f}, {0.0, 0.0, 0.0}, 1.0f, kFrame, before);

    CHECK(aim.facing.turn == 30.0f);
    CHECK(aim.facing.tilt == 10.0f);
    CHECK(aim.facing.roll == 5.0f);
    CHECK(aim.memory.turn == 70.0f);
    CHECK(aim.memory.isSwinging);
}

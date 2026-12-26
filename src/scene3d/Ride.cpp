// Seating a camera on something that moves (see Ride.hpp): the rider's place and the way it faces
// are measured along the mount's axes, then said again as the scene's turn, tilt and roll.

#include "scene3d/Ride.hpp"

#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

constexpr double kRadiansPerDegree = std::numbers::pi / 180.0;
/// Axes that fill less than this part of the box their lengths could are flat.
constexpr double kFlattest = 1e-4;

auto Dot(const WorldPoint& a, const WorldPoint& b) -> double
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

auto Cross(const WorldPoint& a, const WorldPoint& b) -> WorldPoint
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

/// How much space the box on `axes` fills; below 0 if they're mirrored.
auto VolumeOf(const Axes& axes) -> double
{
    return Dot(axes[0], Cross(axes[1], axes[2]));
}

auto IsFlatOrMirrored(const Axes& axes) -> bool
{
    const double longest =
        std::sqrt(Dot(axes[0], axes[0]) * Dot(axes[1], axes[1]) * Dot(axes[2], axes[2]));
    const bool fillsItsBox = VolumeOf(axes) > longest * kFlattest;

    return !fillsItsBox;
}

/// One step towards the rotation nearest `axes` (Newton's way to a polar decomposition).
auto NearerRotation(const Axes& axes) -> Axes
{
    const double volume = VolumeOf(axes);
    const double size = std::cbrt(1.0 / volume); // evens out the scale, so it settles fast
    const Axes across{Cross(axes[1], axes[2]), Cross(axes[2], axes[0]), Cross(axes[0], axes[1])};
    Axes nearer{};

    for (size_t axis = 0; axis < 3; ++axis)
        for (size_t i = 0; i < 3; ++i)
            nearer[axis][i] = 0.5 * (size * axes[axis][i] + across[axis][i] / (size * volume));

    return nearer;
}

/// `local`, measured along `axes`, as measured in the scene.
auto AlongAxes(const Axes& axes, const WorldPoint& local) -> WorldPoint
{
    WorldPoint put{};

    for (size_t i = 0; i < 3; ++i)
        put[i] = axes[0][i] * local[0] + axes[1][i] * local[1] + axes[2][i] * local[2];

    return put;
}

/// The level view's right and up at `turn` and `tilt` (radians), as ViewMatrix has them.
auto LevelRight(double turn) -> WorldPoint
{
    return {std::cos(turn), 0.0, std::sin(turn)};
}

auto LevelUp(double turn, double tilt) -> WorldPoint
{
    return {-std::sin(turn) * std::sin(tilt), std::cos(tilt), std::cos(turn) * std::sin(tilt)};
}

/// The turn, tilt and roll of a view facing `forward`, with `right` to its right.
auto FacingAlong(const WorldPoint& forward, const WorldPoint& right) -> Facing
{
    const double level = std::hypot(forward[0], forward[2]);
    const double tilt = std::atan2(forward[1], level);
    // Straight up or down has no heading: the right side gives the turn, and nothing rolls.
    const double turn =
        level > 1e-6 ? std::atan2(forward[0], -forward[2]) : std::atan2(right[2], right[0]);
    const double roll = std::atan2(Dot(right, LevelUp(turn, tilt)), Dot(right, LevelRight(turn)));

    return {static_cast<float>(turn / kRadiansPerDegree),
            static_cast<float>(tilt / kRadiansPerDegree),
            static_cast<float>(roll / kRadiansPerDegree)};
}

/// `own`, a facing measured along `axes`, as measured in the scene.
auto TurnedWith(const Axes& axes, Facing own) -> Facing
{
    if (axes == kSceneAxes)
        return own; // to the bit

    const double turn = own.turn * kRadiansPerDegree;
    const double tilt = own.tilt * kRadiansPerDegree;
    const double roll = own.roll * kRadiansPerDegree;
    const WorldPoint forward{std::sin(turn) * std::cos(tilt), std::sin(tilt),
                             -std::cos(turn) * std::cos(tilt)};
    const WorldPoint levelRight = LevelRight(turn);
    const WorldPoint levelUp = LevelUp(turn, tilt);
    WorldPoint right{};

    for (size_t i = 0; i < 3; ++i)
        right[i] = levelRight[i] * std::cos(roll) + levelUp[i] * std::sin(roll);

    return FacingAlong(AlongAxes(axes, forward), AlongAxes(axes, right));
}

} // namespace

auto AxesOf(const Matrix& transform) -> Axes
{
    Axes axes{};

    for (size_t axis = 0; axis < 3; ++axis)
        for (size_t i = 0; i < 3; ++i)
            axes[axis][i] = transform[axis * 4 + i];

    if (IsFlatOrMirrored(axes))
        return kSceneAxes;

    constexpr int kMostSteps = 40;

    for (int step = 0; step < kMostSteps; ++step)
        axes = NearerRotation(axes);

    return axes;
}

auto SeatOn(const Mount& mount, const WorldPoint& offset, Facing own) -> Seat
{
    const WorldPoint from = AlongAxes(mount.axes, offset);
    const WorldPoint eye{mount.middle[0] + from[0], mount.middle[1] + from[1],
                         mount.middle[2] + from[2]};

    return {eye, TurnedWith(mount.axes, own)};
}

} // namespace gv::scene3d

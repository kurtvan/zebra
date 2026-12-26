// Turning a view towards a target (see Aim.hpp): the target's compass heading is the turn and its
// height the tilt, so a view turned fully to it doesn't roll.

#include "scene3d/Aim.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

constexpr double kDegreesPerRadian = 180.0 / std::numbers::pi;

/// The turn to face a target at compass `heading`, `offPlumb` degrees from straight up or down.
auto TurnTowards(float heading, double offPlumb, float held, double seconds, bool wasSwinging)
    -> AimMemory
{
    if (offPlumb < kAimHoldDegrees)
        return {held, wasSwinging};

    const bool isNearPlumb = offPlumb < kAimSteadyDegrees;
    if (!isNearPlumb && !wasSwinging)
        return {heading, false};

    const float gap = std::remainder(heading - held, 360.0f);
    // Twice as fast once clear of straight up or down, so it catches a target that goes on moving.
    const double speed = kAimSwingDegreesPerSecond * (isNearPlumb ? 1.0 : 2.0);
    const float step = static_cast<float>(speed * seconds);

    if (std::abs(gap) <= step)
        return {heading, false};

    return {held + std::clamp(gap, -step, step), true};
}

/// `own` turned `amount` of the short way to `target`, evenly.
auto Between(Facing own, Facing target, float amount) -> Facing
{
    if (amount <= 0.0f)
        return own;

    const float share = std::min(amount, 1.0f);
    const float turnBy = std::remainder(target.turn - own.turn, 360.0f);
    return {own.turn + turnBy * share, own.tilt + (target.tilt - own.tilt) * share,
            own.roll * (1.0f - share)};
}

} // namespace

auto AimAt(Facing own,
           const WorldPoint& toTarget,
           float amount,
           double seconds,
           const AimMemory& before) -> Aim
{
    const auto [x, y, z] = toTarget;
    const double level = std::hypot(x, z);

    if (std::hypot(level, y) < 1e-6)
        return {own, before}; // sitting on the target: there's no way to it

    const float tilt = static_cast<float>(std::atan2(y, level) * kDegreesPerRadian);
    const float heading = static_cast<float>(std::atan2(x, -z) * kDegreesPerRadian);
    const double offPlumb = std::atan2(level, std::abs(y)) * kDegreesPerRadian;

    // The first look has nothing to come round from, unless it's straight up or down.
    const float held = before.turn.value_or(offPlumb < kAimHoldDegrees ? own.turn : heading);
    const AimMemory memory = TurnTowards(heading, offPlumb, held, seconds, before.isSwinging);

    return {Between(own, {*memory.turn, tilt}, amount), memory};
}

} // namespace gv::scene3d

#pragma once

// Turning a view towards a target: a Camera's Look at. Pure, so tests check it, and anything
// else that flies (the Raymarch node's landscapes, a camera to come) can aim the same way.

#include "scene3d/Scene3d.hpp"

#include <optional>

namespace gv::scene3d {

/// Which way a view faces, in degrees as CameraView's turn, tilt and roll.
struct Facing {
    float turn{0.0f}, tilt{0.0f}, roll{0.0f};
};

/// What an aim carries from one frame to the next, for a target that passes overhead or underneath.
struct AimMemory {
    std::optional<float> turn{}; //!< The turn it last faced the target with.
    bool isSwinging{false};      //!< Still coming round after passing near straight up or down.
};

struct Aim {
    Facing facing{};
    AimMemory memory{};
};

/// Nearer straight up or down than this (degrees), the turn holds: it means nothing there.
inline constexpr float kAimHoldDegrees = 0.5f;
/// Nearer straight up or down than this (degrees), the turn comes round gradually.
inline constexpr float kAimSteadyDegrees = 10.0f;
/// How fast it comes round, in degrees a second.
inline constexpr float kAimSwingDegreesPerSecond = 180.0f;

/// Where a view facing `own` faces once turned `amount` (0 to 1) of the short way to a target
/// `toTarget` from it. Its roll goes as the turning does, so fully turned it's level. A target
/// passing overhead would spin the view half round at once, so near there it comes round over
/// `seconds`, carrying `before` from the last frame.
auto AimAt(Facing own,
           const WorldPoint& toTarget,
           float amount,
           double seconds,
           const AimMemory& before) -> Aim;

} // namespace gv::scene3d

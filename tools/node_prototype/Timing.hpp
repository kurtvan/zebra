#pragma once

// How fast things move, all in one place to try other values. Everything not here follows the hand
// in the same frame and stops with it.

namespace gv::prototype {

/// Opening or leaving a group: a few hard steps, all alike, so it's seen where it went.
inline constexpr float kFlightSeconds = 0.12f;
inline constexpr int kFlightSteps = 5;

/// Only with leaning turned on (T): how quickly the graph leans into a movement and back, a second.
inline constexpr float kLeanFollows = 11.0f;
inline constexpr float kLeanFades = 9.0f;

} // namespace gv::prototype

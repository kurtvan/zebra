#pragma once

// Seating a camera on something that moves: a Camera's Ride on. Pure, so tests check it, and
// another camera can ride the same way.

#include "scene3d/Aim.hpp"
#include "scene3d/Scene3d.hpp"

namespace gv::scene3d {

/// Where a rider is in the world, and which way it faces.
struct Seat {
    WorldPoint eye{};
    Facing facing{};
};

/// Which way the object `transform` places is turned, with its scaling and stretching taken out.
/// The scene's own axes, so no turn, for one that's mirrored or flattened.
auto AxesOf(const Matrix& transform) -> Axes;

/// A rider `offset` from the middle of `mount` and facing `own`, both measured along its axes.
auto SeatOn(const Mount& mount, const WorldPoint& offset, Facing own) -> Seat;

} // namespace gv::scene3d

#pragma once

// Where some wired-in 3D objects are in the world: their middle, which a Camera's Look at aims at,
// and how they're turned, for its Ride on. It walks the same wires as SceneOf (Scene3d.hpp), but
// draws and compiles nothing. Pure.

#include "model/nodes/NodeDef.hpp"
#include "scene3d/Scene3d.hpp"

#include <optional>

namespace gv::scene3d {

/// The average of the centres of the 3D objects wired into input `input` of `node`, after every
/// Transform on their way, their Number wires applied (`signals`). A Light or a Particles counts as
/// its position. Nullopt when nothing wired in has a place (nothing at all, or an endless ground).
auto MiddleOfWired(const model::Graph& graph,
                   const model::Node& node,
                   int input,
                   const model::SignalValues& signals = {}) -> std::optional<WorldPoint>;

/// The same middle, with the turn of the first of those objects that has a place (input order),
/// its scaling and stretching taken out (AxesOf).
auto MountOfWired(const model::Graph& graph,
                  const model::Node& node,
                  int input,
                  const model::SignalValues& signals = {}) -> std::optional<Mount>;

} // namespace gv::scene3d

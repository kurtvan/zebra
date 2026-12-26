#pragma once

// Where the middle of some wired-in 3D objects is in the world: what a Camera's Look at aims at. It
// walks the same wires as SceneOf (Scene3d.hpp), but draws and compiles nothing. Pure.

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

} // namespace gv::scene3d

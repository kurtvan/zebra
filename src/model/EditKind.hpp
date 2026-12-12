// Tells a slider drag (only setting values changed) from a structural edit, so the app can send
// the engine a cheap update for the first and a full sync for the second. Pure: part of `model`.

#pragma once

#include "model/Performance.hpp"

namespace gv::model {

/// True if `after` differs from `before` only in the values of nodes' settings (the sliders,
/// checkboxes and choices of ParamsFor): same scenes, nodes, wires, files, timeline and canvas.
/// Anything else, even a node moved on the canvas, is structural and gets a full sync.
auto IsValueOnlyEdit(const Performance& before, const Performance& after) -> bool;

} // namespace gv::model

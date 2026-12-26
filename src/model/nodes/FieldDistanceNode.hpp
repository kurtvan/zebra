#pragma once

// The distance shape nodes: one node type, FieldDistance, does each shape
// (FieldDistanceParams::shape), a field of how far every point is from it. Its maths is compiled to
// a shader (field/FieldDistance.hpp).

#include "model/Graph.hpp"

namespace gv::model {

/// "Box distance": the node's name for `shape`, its title on the canvas and in the Add menu.
auto DistanceShapeName(DistanceShape shape) -> const char*;
/// A new node of `shape`, as big as the 3D object of that name.
auto FieldDistanceDefaults(DistanceShape shape) -> FieldDistanceParams;

} // namespace gv::model

#pragma once

// The distance shapes (the FieldDistance node's: Sphere to Plane): how far each point is from a
// shape's surface, negative inside it, as GLSL and its CPU twin. Pure: no GL.
//
// Each is the exact distance, with its exact slope: worked out from the shape, not by sampling.
// Where a slope isn't defined (a sphere's middle, halfway between two of a box's faces) one side is
// picked, so it's always a number.

#include "field/FieldCompiler.hpp"
#include "model/Graph.hpp"

#include <array>
#include <string>

namespace gv::field {

/// A distance shape and the numbers it works from: its node's params, in order.
struct PlacedShape {
    model::DistanceShape shape{model::DistanceShape::Sphere};
    /// Its centre (Plane: the way it faces), then its sizes, where one below 0 counts as 0. Sphere:
    /// radius. Box: width, height, depth, rounding. Cylinder: radius, height. Plane: how far along
    /// its facing it is.
    std::array<double, 7> numbers{};
};
/// How far `p` is from the shape's surface, and the slope of that there.
auto DistanceAt(const PlacedShape& placed, std::array<double, 3> p) -> Dual;

/// The prelude helper that does the same: `vec4 <name>(vec3 p, vec3 centre, vec4 sizes)`.
auto DistanceHelper(model::DistanceShape shape) -> std::string;
/// The prelude's helpers (gvSphereDistance to gvPlaneDistance).
auto DistanceGlsl() -> const char*;

} // namespace gv::field

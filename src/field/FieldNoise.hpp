#pragma once

// Noise for fields: value and gradient noise, 2D and 3D, with exact gradients, as GLSL (for FieldCompiler's
// prelude) and its CPU twin. Pure: no GL.
//
// Hashing is integers only (lowbias32, by Chris Wellons), never sin: `fract(sin(x) * 43758.5)` depends on how
// each GPU rounds a big sine, so the same seed would look different on different machines. Integer maths is
// exact everywhere, so a seed gives the same noise on every GPU and on the CPU.

#include "field/FieldCompiler.hpp"

#include <array>
#include <cstdint>

namespace gv::field {

/// The GLSL helpers: `vec4 gvFieldNoise(vec3 p, int kind, int dims, float scale, float seed)`, value in .x and
/// gradient in .yzw. Part of Prelude().
auto NoiseGlsl() -> const char*;

/// The same integer hash as the GLSL's.
auto HashBits(std::uint32_t x) -> std::uint32_t;

/// Noise at `p`, as the GLSL works it out: kind 0 value noise, 1 gradient noise; dims 2 reads only x and y
/// (and its gradient's z is 0). Both are within -1..1. Scale is the size of a grid cell; seed is rounded to a
/// whole number.
auto NoiseAt(int kind, int dims, double scale, double seed, std::array<double, 3> p) -> Dual;

/// The most the noise can change per unit moved, for Bound.
auto NoiseLipschitz(int kind, int dims, double scale) -> double;

} // namespace gv::field

#pragma once

// Octaves: a field added up at finer and finer scales, as GLSL and its CPU twin. Pure: no GL.
//
// It is the first node that samples a field at a moved position. The compiler emits the layered sub-patch as
// its own function (FieldProgram::functions), and each octave calls it at `move * p`. By the chain rule, the
// gradient of f(M p) is Mᵀ ∇f(M p) (PullBack), so slopes stay exact. Move, Rotate and Warp can reuse both.

#include "field/FieldCompiler.hpp"

#include <array>
#include <functional>
#include <string>

namespace gv::field {

/// A linear move of space, by columns, as GLSL's mat3.
using Matrix = std::array<std::array<double, 3>, 3>;

/// `move * p`.
auto Apply(const Matrix& move, std::array<double, 3> p) -> std::array<double, 3>;
/// The value and gradient of f(move * p), given f's at move * p: the gradient becomes moveᵀ ∇f.
auto PullBack(const Dual& atMoved, const Matrix& move) -> Dual;

/// Octaves' settings, from its uniforms: count (a fraction fades the last copy in), how many times finer and
/// fainter each copy is, and how many of the coarsest to leave out (rounded to a whole number).
struct OctaveSettings
{
    double count{5.0};
    double scaleStep{2.0};
    double gain{0.5};
    double first{0.0};
};

/// The turn between one copy and the next, so their grids don't line up: about the z axis for a 2D field
/// (so it stays 2D), or a fixed 3D turn (both rational, so exact on every GPU).
auto OctaveTurn(int dims) -> Matrix;

/// The sum over octaves o in the band of weight * gain^o * f(M_o p), where M_o = (scaleStep * turn)^o, with
/// its exact gradient. `field` is the layered field; `dims` is its dims.
auto LayerOctaves(const OctaveSettings& settings, int dims, std::array<double, 3> p, const std::function<Dual(std::array<double, 3>)>& field) -> Dual;

/// The most the layered field can change per unit moved, given the input field's: each copy's is its own
/// times its scale, times its amplitude.
auto OctavesLipschitz(const OctaveSettings& settings, double inputLipschitz) -> double;

/// The prelude's helpers for moved positions: `gvFieldPullBack` and the turns.
auto MovedPositionGlsl() -> const char*;
/// `vec4 <name>(vec3 p, float count, float scaleStep, float gain, float first)`, the loop that calls the
/// layered field's function `field` (whose dims are `dims`).
auto OctavesGlsl(const std::string& name, const std::string& field, int dims) -> std::string;

} // namespace gv::field

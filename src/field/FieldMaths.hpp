#pragma once

// The field maths operations (the FieldMath node's, Add to Length): each one's GLSL helper, its CPU
// twin and what it does to a distance bound. Pure: no GL. FieldCompiler.cpp calls these for every
// maths step.
//
// Every helper carries the value and its exact gradient (dual numbers, vec4(value, d/dx, d/dy,
// d/dz)), by the chain rule. Where a function isn't defined (the log of 0, say) it keeps to a safe
// number, the same on the GPU and the CPU, and its slope there is 0.

#include "field/FieldCompiler.hpp"

#include <array>
#include <span>
#include <string>

namespace gv::field {

/// A maths step's inputs at one point: its fields' values and gradients, then its settings'
/// numbers.
struct MathsArguments
{
    std::array<Dual, 3> fields{};
    std::array<double, 4> settings{};
};
/// The value and gradient `op` gives, as its GLSL helper works them out.
auto MathsAt(Op op, const MathsArguments& arguments) -> Dual;

/// What a maths step's distance bound depends on.
struct MathsBoundArguments
{
    std::array<DistanceBound, 3> bounds{}; //!< Each field input's.
    /// Each field input's value at one point: its value everywhere where its bound's lipschitz is
    /// 0.
    std::array<double, 3> constants{};
    std::array<double, 4> settings{};
};
/// How far `op`'s field can be trusted as a distance, given its inputs'.
auto MathsBound(Op op, const MathsBoundArguments& arguments) -> DistanceBound;

/// The GLSL expression for a maths step: its helper called with its fields' and settings' GLSL.
auto MathsCallGlsl(Op op,
                   std::span<const std::string> fields,
                   std::span<const std::string> settings) -> std::string;

/// The prelude's maths helpers (gvFieldMul to gvFieldLength).
auto MathsGlsl() -> const char*;

} // namespace gv::field

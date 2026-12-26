#pragma once

// Field patches compiled to one shader function. Pure: no GL, so tests check the source text and the maths.
//
// A field is a number at every point in space. Compile walks the Field wires up from the node whose field is
// wanted and lists each node's maths once, in wire order, as Steps. FunctionGlsl writes the steps as a GLSL ES
// 3.00 function `vec4 <name>(vec3 p)`: the field's value at p in .x and its exact gradient (d/dx, d/dy, d/dz)
// in .yzw. Every step carries both (dual numbers), by the chain rule, so lighting and slopes never sample.
//
// Settings (and the Number wires into them) are uniforms, not literals: the source depends only on how the
// nodes are wired, so moving a slider never changes it (and never recompiles), and the same patch always gives
// the same text, which can key a cache. UniformValues gives this frame's numbers for them.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <array>
#include <span>
#include <string>
#include <vector>

namespace gv::field {

/// What one step does. Steps read earlier steps (Step::in) and uniforms (Step::uniform).
enum class Op
{
    Position, //!< The point's coordinate Step::axis.
    Uniform,  //!< The same number everywhere: uniform Step::uniform.
    Add,      //!< in[0] + in[1]
    Subtract, //!< in[0] - in[1]
    Multiply, //!< in[0] * in[1]
    Mix,      //!< From in[0] to in[1] by in[2].
    Remap,    //!< in[0] from uniforms u..u+1 onto u+2..u+3, in a straight line (u: Step::uniform).
    Clamp,    //!< in[0] kept between uniforms u and u+1.
    Smoothstep, //!< in[0] smoothstepped from uniform u (0) to u+1 (1).
    Abs,        //!< |in[0]|
    Sign,       //!< -1, 0 or 1.
    Floor,      //!< in[0] rounded down.
    Fract,      //!< in[0] minus its Floor.
    Mod,        //!< in[0] wrapped into 0..in[1] (in[0] as it is where in[1] is 0).
    Step,       //!< 0 below uniform u, 1 from it up.
    Min,        //!< The lower of in[0] and in[1].
    Max,        //!< The higher.
    SmoothMin,  //!< Min, blended smoothly where they're within uniform u of each other.
    SmoothMax,  //!< Max, blended likewise.
    Pow,        //!< |in[0]| to the power in[1].
    Exp,        //!< e to the power in[0].
    Log,        //!< The natural log of in[0] (of a tiny number where in[0] is at or below it).
    Sqrt,       //!< The square root of in[0] (0 where in[0] is at or below 0).
    Sin,        //!< The sine of in[0], in radians.
    Cos,        //!< The cosine of in[0], in radians.
    Atan2,      //!< The angle of the point (in[1], in[0]), -pi..pi.
    Length,     //!< The length of (in[0], in[1], in[2]).
    Noise, //!< Step::kind noise (0 value, 1 gradient) in Step::dims, with scale u and seed u+1 (FieldNoise.hpp).
    Literal, //!< The same number everywhere: Step::value (an Expression's number).
    Octaves, //!< Function Step::function layered, with count, scale step, gain and first at u..u+3 (FieldOctaves.hpp).
    Space, //!< Function Step::function looked up at a moved position: SpaceOp Step::kind, offset fields in[], settings from u (FieldSpace.hpp).
    /// How far p is from the model::DistanceShape Step::kind, settings from u (FieldDistance.hpp).
    Distance,
    /// Which of the Cells node's points is nearest: only for the Cells steps that read it, not a
    /// field itself. In Step::dims, with size, jitter and seed from u (FieldCells.hpp).
    CellSearch,
    Cells, //!< The model::CellsOutput Step::kind, given the CellSearch in[0]; settings from u.
};

struct Step
{
    Op op{Op::Uniform};
    int axis{0};                 //!< Position: 0 x, 1 y, 2 z.
    int uniform{-1};             //!< Uniform: its index; maths: its first setting's.
    int settings{0};             //!< Maths: how many settings it has, from uniform on.
    std::array<int, 3> in{-1, -1, -1}; //!< Earlier steps, by index.
    /// Noise: 0 value, 1 gradient. Space: its model::SpaceOp. Distance: its model::DistanceShape.
    /// Cells: its model::CellsOutput.
    int kind{0};
    int dims{2};                 //!< Noise and Cells: 2 or 3.
    float value{0.0f};           //!< Literal: its number.
    int function{-1};            //!< Octaves, Space: the FieldProgram::functions it calls.

    auto operator==(const Step&) const -> bool = default;
};

/// Where a uniform's number comes from: a node's param (model::ParamDef::name), moved by its wire if any.
struct UniformSource
{
    std::string node;
    std::string param;

    auto operator==(const UniformSource&) const -> bool = default;
};

/// A sub-patch compiled as its own function of position, so a step can call it at moved positions (each of
/// Octaves' copies, or where Space moves it). Its steps index its own steps; it reads the program's uniforms.
struct FieldFunction
{
    std::vector<Step> steps;
    int dims{2};

    auto operator==(const FieldFunction&) const -> bool = default;
};

/// A compiled field: its steps, the last of which is the field.
struct FieldProgram
{
    std::vector<Step> steps;
    /// Called by steps (Step::function), here or in a later function: callees always come before callers.
    std::vector<FieldFunction> functions;
    std::vector<UniformSource> uniforms; //!< By index.
    /// 2, or 3 if any Position is z. A 2D field doesn't change along z; whatever draws it decides what that
    /// means (a picture takes the slice z = 0; a 3D view extends a 2D field upward, like a terrain height).
    int dims{2};
    std::string error; //!< Why it didn't compile, in plain words; empty if it did.

    auto operator==(const FieldProgram&) const -> bool = default;
};

/// The field of `node`'s output `output`. A field input with nothing wired in is its number (a uniform).
auto Compile(const model::Graph& graph, const std::string& node, int output = 0) -> FieldProgram;

/// The GLSL functions FunctionGlsl's output calls, once per shader (guarded, so including it twice is fine).
/// Also `float gvFieldBlur`, which a shader may set before it calls a field: Noise fades out its blobs smaller
/// than that, so far detail costs less and doesn't shimmer. 0, unless it's set.
auto Prelude() -> const char*;
/// `vec4 <name>(vec3 p)`, after `uniform float <name>_u[N];` if it has uniforms, and the functions it calls
/// (`<name>_f<k>`, and `<name>_octaves<k>` for the Octaves loop around one). Needs Prelude() before it.
/// The same program and name always give the same text.
auto FunctionGlsl(const FieldProgram& program, const std::string& name) -> std::string;

/// This frame's number for each uniform: its node's param, moved by the Number wire into it (ModulatedNode).
/// A uniform whose node or param is gone is 0.
auto UniformValues(const FieldProgram& program, const model::Graph& graph, const model::SignalValues& signals) -> std::vector<float>;

/// A field's value at a point and its gradient there.
struct Dual
{
    double value{0.0};
    std::array<double, 3> gradient{};
};
/// The field at `p`, worked out on the CPU exactly as the GLSL does: for tests, and for a number at one point.
auto Evaluate(const FieldProgram& program, std::span<const float> uniforms, std::array<double, 3> p) -> Dual;

/// How far a field's values can be trusted as distances, for stepping along a ray.
struct DistanceBound
{
    /// The most the field changes per unit moved (its Lipschitz bound): a ray can step value / lipschitz
    /// without passing a surface. Infinite: no bound (two varying fields multiplied, say).
    double lipschitz{0.0};
    bool exact{false}; //!< The value is the exact signed distance to where it's 0 (a Position, say).
};
/// The field's bound with these uniforms' numbers.
auto Bound(const FieldProgram& program, std::span<const float> uniforms) -> DistanceBound;

/// How far along x, y and z a field goes before it repeats exactly: 0 where it isn't known to, infinite where
/// it never changes. For looking it up near the origin instead of very far out, where a float is too coarse.
auto PeriodOf(const FieldProgram& program, std::span<const float> uniforms)
    -> std::array<double, 3>;

} // namespace gv::field

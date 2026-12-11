#pragma once

// The space operations (the FieldSpace node's: Move, Rotate, Scale, Offset, Repeat, Periodic,
// Polar): the
// input field is looked up at a moved position, as GLSL and its CPU twin. Pure: no GL.
//
// Each one finds where p is moved to (q) and how that move stretches space (its Jacobian, dq/dp).
// The field
// is called at q, and its gradient is pulled back through the Jacobian: the gradient of f(q(p)) is
// Jᵀ ∇f(q)
// (FieldOctaves.hpp's PullBack), so slopes stay exact. Periodic blends several lookups, so it has
// its own.

#include "field/FieldCompiler.hpp"
#include "field/FieldMaths.hpp"
#include "field/FieldOctaves.hpp"
#include "model/Graph.hpp"

#include <array>
#include <functional>
#include <string>

namespace gv::field {

/// The numbers a space operation works from: the offset fields (Offset's, else 0), then its
/// settings
/// (what the node's params after the offset numbers hold, in order).
struct SpaceArguments
{
    std::array<Dual, 3> offsets{};
    std::array<double, 4> settings{};
};

/// Where `p` is looked up, and how that move stretches space.
struct MovedSpace
{
    std::array<double, 3> position{};
    Matrix jacobian{}; //!< By columns: column c is d(position)/d(p[c]).
};
/// The move `op` makes at `p`. Periodic isn't one move (it blends several): see PeriodicAt.
auto MoveSpace(model::SpaceOp op,
               const SpaceArguments& arguments,
               std::array<double, 3> p) -> MovedSpace;

/// The field blended into itself so it joins up every `period` (0: not along that axis), with its
/// gradient.
auto PeriodicAt(const SpaceArguments& arguments,
                std::array<double, 3> p,
                const std::function<Dual(std::array<double, 3>)>& field) -> Dual;

/// The most the moved field can change per unit moved, given the input's and (Offset) the offset
/// fields'.
auto SpaceLipschitz(model::SpaceOp op,
                    double inputLipschitz,
                    const std::array<double, 3>& offsetLipschitz,
                    const std::array<double, 4>& settings) -> double;

/// The prelude's helpers: `gvFieldSpace` and its turns.
auto SpaceGlsl() -> const char*;
/// `<name>_space` and `<name>_periodic`: the lookups at a moved position, around the function
/// `field`.
auto SpaceFunctionsGlsl(const std::string& name, const std::string& field) -> std::string;

} // namespace gv::field

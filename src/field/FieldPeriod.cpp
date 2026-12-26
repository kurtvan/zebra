// How far along each axis a field goes before it repeats exactly (PeriodOf, FieldCompiler.hpp), worked out step
// by step from the maths it's made of.

#include "field/FieldCompiler.hpp"

#include <limits>

namespace gv::field {

namespace {

using Period = std::array<double, 3>;
constexpr double kNeverChanges = std::numeric_limits<double>::infinity();
constexpr Period kConstant{kNeverChanges, kNeverChanges, kNeverChanges};

/// The period of a field made from two others, point by point: theirs, where they agree.
auto Shared(const Period& a, const Period& b) -> Period
{
    Period shared{};
    for (size_t axis = 0; axis < 3; ++axis)
    {
        const bool same = a[axis] == b[axis] || b[axis] == kNeverChanges;
        shared[axis] = same ? a[axis] : a[axis] == kNeverChanges ? b[axis] : 0.0;
    }
    return shared;
}

auto PeriodOfSteps(const FieldProgram& program,
                   const std::vector<Step>& steps,
                   std::span<const float> uniforms) -> Period;

/// A Space step's period: what Make periodic gives it, or its function's where it's only slid along.
auto SpacePeriod(const FieldProgram& program, const Step& step, std::span<const float> uniforms)
    -> Period
{
    const auto& function = program.functions[static_cast<size_t>(step.function)];
    Period period = PeriodOfSteps(program, function.steps, uniforms);
    if (period == kConstant)
        return period;

    const auto op = static_cast<model::SpaceOp>(step.kind);
    if (op == model::SpaceOp::Move)
        return period;
    if (op != model::SpaceOp::Periodic)
        return {};

    for (int axis = 0; axis < 3; ++axis)
    {
        const auto at = static_cast<size_t>(step.uniform + axis);
        const double every = at < uniforms.size() ? uniforms[at] : 0.0;
        if (every >= 1e-4) // as the shader decides whether to wrap this axis
            period[static_cast<size_t>(axis)] = every;
    }
    return period;
}

auto PeriodOfStep(const FieldProgram& program,
                  const Step& step,
                  const std::vector<Period>& before,
                  std::span<const float> uniforms) -> Period
{
    Period period = kConstant;
    switch (step.op)
    {
        case Op::Position:
            period[static_cast<size_t>(step.axis)] = 0.0;
            return period;
        case Op::Distance:
            return {}; // one shape, in one place
        case Op::Noise:
        case Op::CellSearch:
            return {0.0, 0.0, step.dims == 3 ? 0.0 : kNeverChanges};
        case Op::Octaves: {
            const auto& function = program.functions[static_cast<size_t>(step.function)];
            const bool same = PeriodOfSteps(program, function.steps, uniforms) == kConstant;
            return same ? kConstant : Period{};
        }
        case Op::Space:
            return SpacePeriod(program, step, uniforms);
        default:
            break;
    }

    // Maths, or a number: it repeats wherever all its inputs do.
    for (const int input : step.in)
    {
        if (input >= 0)
            period = Shared(period, before[static_cast<size_t>(input)]);
    }
    return period;
}

auto PeriodOfSteps(const FieldProgram& program,
                   const std::vector<Step>& steps,
                   std::span<const float> uniforms) -> Period
{
    std::vector<Period> periods;
    for (const Step& step : steps)
        periods.push_back(PeriodOfStep(program, step, periods, uniforms));

    return periods.empty() ? kConstant : periods.back();
}

} // namespace

auto PeriodOf(const FieldProgram& program, std::span<const float> uniforms) -> std::array<double, 3>
{
    return PeriodOfSteps(program, program.steps, uniforms);
}

} // namespace gv::field

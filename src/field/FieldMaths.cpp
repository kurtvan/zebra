// The field maths operations on the CPU, each line for line its GLSL helper (FieldMaths.hpp), and
// their distance bounds. The GLSL helpers themselves are in FieldMathsGlsl.cpp.

#include "field/FieldMaths.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gv::field {

namespace {

constexpr double kUnbounded = std::numeric_limits<double>::infinity();
constexpr double kSmallestLogged = 1e-6; //!< Log: numbers below this are logged as this.

using Arguments = MathsArguments;
using BoundArguments = MathsBoundArguments;

// --- Dual numbers --------------------------------------------------------------------------------

/// The field f(a) given f's value and slope at a: by the chain rule its gradient is f'(a) a'.
auto Chain(const Dual& a, double value, double slope) -> Dual
{
    Dual result{value, {}};
    for (size_t axis = 0; axis < 3; ++axis)
        result.gradient[axis] = slope * a.gradient[axis];
    return result;
}

/// a k + b l, value and gradient alike.
auto Combine(const Dual& a, double k, const Dual& b, double l) -> Dual
{
    Dual result{a.value * k + b.value * l, {}};
    for (size_t axis = 0; axis < 3; ++axis)
        result.gradient[axis] = a.gradient[axis] * k + b.gradient[axis] * l;
    return result;
}

auto Flat(double value) -> Dual
{
    return {value, {}};
}

auto SignOf(double x) -> double
{
    if (x == 0.0)
        return 0.0;
    return x > 0.0 ? 1.0 : -1.0;
}

// --- Values and gradients, as the GLSL helpers work them out -------------------------------------

auto AddAt(const Arguments& m) -> Dual
{
    return Combine(m.fields[0], 1.0, m.fields[1], 1.0);
}

auto SubtractAt(const Arguments& m) -> Dual
{
    return Combine(m.fields[0], 1.0, m.fields[1], -1.0);
}

auto MultiplyAt(const Arguments& m) -> Dual
{
    const Dual& a = m.fields[0];
    const Dual& b = m.fields[1];

    Dual product = Combine(a, b.value, b, a.value);
    product.value = a.value * b.value;
    return product;
}

/// a + (b - a) t, so its gradient is a' + (b' - a') t + (b - a) t'.
auto MixAt(const Arguments& m) -> Dual
{
    const Dual& t = m.fields[2];
    const Dual difference = Combine(m.fields[1], 1.0, m.fields[0], -1.0);

    Dual mixed = Combine(Combine(m.fields[0], 1.0, difference, t.value), 1.0, t, difference.value);
    mixed.value = m.fields[0].value + difference.value * t.value;
    return mixed;
}

auto RemapAt(const Arguments& m) -> Dual
{
    const auto [low, high, toLow, toHigh] = m.settings;
    const double slope = high == low ? 0.0 : (toHigh - toLow) / (high - low);
    const double value = toLow + (m.fields[0].value - low) * slope;
    return Chain(m.fields[0], value, slope);
}

auto ClampAt(const Arguments& m) -> Dual
{
    const double low = m.settings[0];
    const double high = m.settings[1];
    const double x = m.fields[0].value;
    const bool inside = x > low && x < high;
    return Chain(m.fields[0], std::min(std::max(x, low), high), inside ? 1.0 : 0.0);
}

auto SmoothstepAt(const Arguments& m) -> Dual
{
    const double low = m.settings[0];
    const double high = m.settings[1];
    const double x = m.fields[0].value;

    if (high == low)
        return Flat(x < low ? 0.0 : 1.0);

    const double t = std::clamp((x - low) / (high - low), 0.0, 1.0);
    const double slope = 6.0 * t * (1.0 - t) / (high - low);
    return Chain(m.fields[0], t * t * (3.0 - 2.0 * t), slope);
}

auto AbsAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;
    return Chain(m.fields[0], std::abs(x), SignOf(x));
}

auto SignAt(const Arguments& m) -> Dual
{
    return Flat(SignOf(m.fields[0].value));
}

auto FloorAt(const Arguments& m) -> Dual
{
    return Flat(std::floor(m.fields[0].value));
}

auto FractAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;
    return Chain(m.fields[0], x - std::floor(x), 1.0);
}

/// a - b floor(a / b): its gradient is a' - floor(a / b) b'. Every 0 leaves a as it is.
auto ModAt(const Arguments& m) -> Dual
{
    const Dual& a = m.fields[0];
    const Dual& b = m.fields[1];

    if (b.value == 0.0)
        return a;

    const double times = std::floor(a.value / b.value);
    return Combine(a, 1.0, b, -times);
}

auto StepAt(const Arguments& m) -> Dual
{
    const bool belowEdge = m.fields[0].value < m.settings[0];
    return Flat(belowEdge ? 0.0 : 1.0);
}

auto MinAt(const Arguments& m) -> Dual
{
    const bool bIsLower = m.fields[1].value < m.fields[0].value;
    return bIsLower ? m.fields[1] : m.fields[0];
}

auto MaxAt(const Arguments& m) -> Dual
{
    const bool bIsHigher = m.fields[1].value > m.fields[0].value;
    return bIsHigher ? m.fields[1] : m.fields[0];
}

/// The quadratic smooth minimum: within `smoothness` of each other, a and b blend, and the blend's
/// gradient is the same blend of theirs (the bend's own slope cancels out).
auto SmoothMinOf(const Dual& a, const Dual& b, double smoothness) -> Dual
{
    if (smoothness <= 0.0)
        return b.value < a.value ? b : a;

    const double h = std::clamp(0.5 + 0.5 * (b.value - a.value) / smoothness, 0.0, 1.0);

    Dual blend = Combine(a, h, b, 1.0 - h);
    blend.value -= smoothness * h * (1.0 - h);
    return blend;
}

auto SmoothMinAt(const Arguments& m) -> Dual
{
    return SmoothMinOf(m.fields[0], m.fields[1], m.settings[0]);
}

/// -smoothmin(-a, -b).
auto SmoothMaxAt(const Arguments& m) -> Dual
{
    const Dual negativeA = Chain(m.fields[0], -m.fields[0].value, -1.0);
    const Dual negativeB = Chain(m.fields[1], -m.fields[1].value, -1.0);
    const Dual lower = SmoothMinOf(negativeA, negativeB, m.settings[0]);
    return Chain(lower, -lower.value, -1.0);
}

/// |a| to the power b: |a|^b (b sign(a) a' / |a| + ln|a| b'). At a = 0 it's 0 (or 1 when b <= 0).
auto PowAt(const Arguments& m) -> Dual
{
    const Dual& a = m.fields[0];
    const Dual& b = m.fields[1];
    const double base = std::abs(a.value);

    if (base == 0.0)
        return Flat(b.value > 0.0 ? 0.0 : 1.0);

    const double value = std::pow(base, b.value);

    Dual power = Combine(a, b.value * SignOf(a.value) / base, b, std::log(base));
    power = Chain(power, value, value);
    return power;
}

auto ExpAt(const Arguments& m) -> Dual
{
    const double value = std::exp(m.fields[0].value);
    return Chain(m.fields[0], value, value);
}

auto LogAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;

    if (x <= kSmallestLogged)
        return Flat(std::log(kSmallestLogged));

    return Chain(m.fields[0], std::log(x), 1.0 / x);
}

auto SqrtAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;

    if (x <= 0.0)
        return Flat(0.0);

    const double root = std::sqrt(x);
    return Chain(m.fields[0], root, 0.5 / root);
}

auto SinAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;
    return Chain(m.fields[0], std::sin(x), std::cos(x));
}

auto CosAt(const Arguments& m) -> Dual
{
    const double x = m.fields[0].value;
    return Chain(m.fields[0], std::cos(x), -std::sin(x));
}

/// The angle of (x, y) = (b, a): its gradient is (x y' - y x') / (x² + y²). At (0, 0) it's 0.
auto Atan2At(const Arguments& m) -> Dual
{
    const Dual& y = m.fields[0];
    const Dual& x = m.fields[1];
    const double lengthSquared = y.value * y.value + x.value * x.value;

    if (lengthSquared == 0.0)
        return Flat(0.0);

    Dual angle = Combine(y, x.value / lengthSquared, x, -y.value / lengthSquared);
    angle.value = std::atan2(y.value, x.value);
    return angle;
}

/// The length of (a, b, c): its gradient is (a a' + b b' + c c') / length. At (0, 0, 0) it's 0.
auto LengthAt(const Arguments& m) -> Dual
{
    const auto& [a, b, c] = m.fields;
    const double length = std::sqrt(a.value * a.value + b.value * b.value + c.value * c.value);

    if (length == 0.0)
        return Flat(0.0);

    Dual result = Combine(Combine(a, a.value, b, b.value), 1.0, c, c.value);
    return Chain(result, length, 1.0 / length);
}

// --- Distance bounds -----------------------------------------------------------------------------

auto Varies(const BoundArguments& m, int input) -> bool
{
    return m.bounds[static_cast<size_t>(input)].lipschitz != 0.0;
}

/// A distance moved by a constant is still one.
auto SumBound(const BoundArguments& m) -> DistanceBound
{
    const auto& [a, b, unused] = m.bounds;
    const bool aMovedByConstant = a.exact && !Varies(m, 1);
    const bool bMovedByConstant = b.exact && !Varies(m, 0);
    return {a.lipschitz + b.lipschitz, aMovedByConstant || bMovedByConstant};
}

/// A field times a constant changes that many times as fast; two varying fields have no bound.
auto MultiplyBound(const BoundArguments& m) -> DistanceBound
{
    if (Varies(m, 0) && Varies(m, 1))
        return {kUnbounded, false};

    const size_t varying = Varies(m, 0) ? 0 : 1;
    const double factor = std::abs(m.constants[1 - varying]);
    const DistanceBound& field = m.bounds[varying];
    return {factor * field.lipschitz, field.exact && factor == 1.0};
}

auto MixBound(const BoundArguments& m) -> DistanceBound
{
    const auto& [a, b, t] = m.constants;

    if (!Varies(m, 2))
        return {std::abs(1.0 - t) * m.bounds[0].lipschitz + std::abs(t) * m.bounds[1].lipschitz};

    if (!Varies(m, 0) && !Varies(m, 1))
        return {std::abs(b - a) * m.bounds[2].lipschitz};

    return {kUnbounded};
}

auto RemapBound(const BoundArguments& m) -> DistanceBound
{
    const auto [low, high, toLow, toHigh] = m.settings;
    const double factor = high == low ? 0.0 : std::abs((toHigh - toLow) / (high - low));
    return {factor * m.bounds[0].lipschitz, m.bounds[0].exact && factor == 1.0};
}

/// Smoothstep's steepest slope is 1.5 / (high - low).
auto SmoothstepBound(const BoundArguments& m) -> DistanceBound
{
    const double width = std::abs(m.settings[1] - m.settings[0]);

    if (!Varies(m, 0))
        return {0.0};

    if (width == 0.0)
        return {kUnbounded};

    return {1.5 / width * m.bounds[0].lipschitz};
}

/// Abs, Clamp, Sin and Cos never change faster than their input does.
auto InputBound(const BoundArguments& m) -> DistanceBound
{
    return {m.bounds[0].lipschitz};
}

/// Min, Max and their smooth forms follow one input or a blend of both.
auto SteeperBound(const BoundArguments& m) -> DistanceBound
{
    return {std::max(m.bounds[0].lipschitz, m.bounds[1].lipschitz)};
}

/// A unit vector times the inputs' gradients: at most the root of their squares' sum.
auto LengthBound(const BoundArguments& m) -> DistanceBound
{
    double sumOfSquares = 0.0;
    for (const DistanceBound& input : m.bounds)
        sumOfSquares += input.lipschitz * input.lipschitz;
    return {std::sqrt(sumOfSquares)};
}

/// Jumps (Floor, Step) and endless slopes (Exp, Log at 0): no bound unless every input is constant.
auto ConstantOnlyBound(const BoundArguments& m) -> DistanceBound
{
    const bool anyVaries = Varies(m, 0) || Varies(m, 1) || Varies(m, 2);
    return {anyVaries ? kUnbounded : 0.0};
}

// --- The table -----------------------------------------------------------------------------------

struct MathsOp
{
    Op op;
    const char* helper; //!< The GLSL function; Add and Subtract are vec4's own + and -.
    Dual (*at)(const Arguments&);
    DistanceBound (*bound)(const BoundArguments&);
};

constexpr MathsOp kMathsOps[] = {
    {Op::Add, "+", AddAt, SumBound},
    {Op::Subtract, "-", SubtractAt, SumBound},
    {Op::Multiply, "gvFieldMul", MultiplyAt, MultiplyBound},
    {Op::Mix, "gvFieldMix", MixAt, MixBound},
    {Op::Remap, "gvFieldRemap", RemapAt, RemapBound},
    {Op::Clamp, "gvFieldClamp", ClampAt, InputBound},
    {Op::Smoothstep, "gvFieldSmoothstep", SmoothstepAt, SmoothstepBound},
    {Op::Abs, "gvFieldAbs", AbsAt, InputBound},
    {Op::Sign, "gvFieldSign", SignAt, ConstantOnlyBound},
    {Op::Floor, "gvFieldFloor", FloorAt, ConstantOnlyBound},
    {Op::Fract, "gvFieldFract", FractAt, ConstantOnlyBound},
    {Op::Mod, "gvFieldMod", ModAt, ConstantOnlyBound},
    {Op::Step, "gvFieldStep", StepAt, ConstantOnlyBound},
    {Op::Min, "gvFieldMin", MinAt, SteeperBound},
    {Op::Max, "gvFieldMax", MaxAt, SteeperBound},
    {Op::SmoothMin, "gvFieldSmoothMin", SmoothMinAt, SteeperBound},
    {Op::SmoothMax, "gvFieldSmoothMax", SmoothMaxAt, SteeperBound},
    {Op::Pow, "gvFieldPow", PowAt, ConstantOnlyBound},
    {Op::Exp, "gvFieldExp", ExpAt, ConstantOnlyBound},
    {Op::Log, "gvFieldLog", LogAt, ConstantOnlyBound},
    {Op::Sqrt, "gvFieldSqrt", SqrtAt, ConstantOnlyBound},
    {Op::Sin, "gvFieldSin", SinAt, InputBound},
    {Op::Cos, "gvFieldCos", CosAt, InputBound},
    {Op::Atan2, "gvFieldAtan2", Atan2At, ConstantOnlyBound},
    {Op::Length, "gvFieldLength", LengthAt, LengthBound},
};

auto MathsOpOf(Op op) -> const MathsOp&
{
    const auto index = static_cast<size_t>(static_cast<int>(op) - static_cast<int>(Op::Add));
    return kMathsOps[index];
}

constexpr auto TableIsInOpOrder() -> bool
{
    for (size_t i = 0; i < std::size(kMathsOps); ++i)
    {
        const int expected = static_cast<int>(Op::Add) + static_cast<int>(i);
        if (static_cast<int>(kMathsOps[i].op) != expected)
            return false;
    }
    return static_cast<int>(kMathsOps[std::size(kMathsOps) - 1].op) == static_cast<int>(Op::Length);
}
static_assert(TableIsInOpOrder(), "kMathsOps lists every maths Op, in Op's order");

} // namespace

auto MathsAt(Op op, const MathsArguments& arguments) -> Dual
{
    return MathsOpOf(op).at(arguments);
}

auto MathsBound(Op op, const MathsBoundArguments& arguments) -> DistanceBound
{
    return MathsOpOf(op).bound(arguments);
}

auto MathsCallGlsl(Op op,
                   std::span<const std::string> fields,
                   std::span<const std::string> settings) -> std::string
{
    const std::string helper = MathsOpOf(op).helper;
    const bool isOperator = op == Op::Add || op == Op::Subtract;

    if (isOperator)
        return fields[0] + " " + helper + " " + fields[1];

    std::string call = helper + "(";
    std::string separator;
    for (const auto& list : {fields, settings})
    {
        for (const std::string& argument : list)
        {
            call += separator + argument;
            separator = ", ";
        }
    }
    return call + ")";
}

} // namespace gv::field

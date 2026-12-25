// The space operations in GLSL and on the CPU, line for line the same (FieldSpace.hpp).

#include "field/FieldSpace.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gv::field {

namespace {

using model::SpaceOp;
using Vector = std::array<double, 3>;

constexpr double kSmallest = 1e-4;            // the least a period or scale is taken to be
constexpr double kTurn = 6.28318530718;       // 2 pi, as the GLSL spells it
constexpr double kDegrees = 0.01745329251994; // pi / 180, likewise

auto Identity() -> Matrix
{
    return {{{1.0, 0.0, 0.0}, {0.0, 1.0, 0.0}, {0.0, 0.0, 1.0}}};
}

auto Diagonal(const Vector& scales) -> Matrix
{
    return {{{scales[0], 0.0, 0.0}, {0.0, scales[1], 0.0}, {0.0, 0.0, scales[2]}}};
}

/// `a * b`.
auto Compose(const Matrix& a, const Matrix& b) -> Matrix
{
    Matrix product{};
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
        {
            for (size_t i = 0; i < 3; ++i)
                product[column][row] += a[i][row] * b[column][i];
        }
    }
    return product;
}

auto Transpose(const Matrix& m) -> Matrix
{
    Matrix flipped{};
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            flipped[row][column] = m[column][row];
    }
    return flipped;
}

/// Turning by `degrees` about x, then y, then z.
auto Turn(const Vector& degrees) -> Matrix
{
    const double cx = std::cos(degrees[0] * kDegrees), sx = std::sin(degrees[0] * kDegrees);
    const double cy = std::cos(degrees[1] * kDegrees), sy = std::sin(degrees[1] * kDegrees);
    const double cz = std::cos(degrees[2] * kDegrees), sz = std::sin(degrees[2] * kDegrees);

    const Matrix x{{{1.0, 0.0, 0.0}, {0.0, cx, sx}, {0.0, -sx, cx}}};
    const Matrix y{{{cy, 0.0, -sy}, {0.0, 1.0, 0.0}, {sy, 0.0, cy}}};
    const Matrix z{{{cz, sz, 0.0}, {-sz, cz, 0.0}, {0.0, 0.0, 1.0}}};
    return Compose(z, Compose(y, x));
}

/// A scale kept away from 0, keeping its sign.
auto SafeScale(double scale) -> double
{
    if (std::abs(scale) >= kSmallest)
        return scale;

    return scale < 0.0 ? -kSmallest : kSmallest;
}

auto Sign(double x) -> double
{
    return x > 0.0 ? 1.0 : (x < 0.0 ? -1.0 : 0.0);
}

auto SettingsVector(const SpaceArguments& arguments) -> Vector
{
    return {arguments.settings[0], arguments.settings[1], arguments.settings[2]};
}

auto MoveBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const Vector by = SettingsVector(arguments);
    return {{p[0] - by[0], p[1] - by[1], p[2] - by[2]}, Identity()};
}

auto RotateBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const Matrix inverse = Transpose(Turn(SettingsVector(arguments)));
    return {Apply(inverse, p), inverse};
}

auto ScaleBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const Vector by = SettingsVector(arguments);
    const Vector inverse{1.0 / SafeScale(by[0]), 1.0 / SafeScale(by[1]), 1.0 / SafeScale(by[2])};
    return {{p[0] * inverse[0], p[1] * inverse[1], p[2] * inverse[2]}, Diagonal(inverse)};
}

/// p + amount * (a, b, c): each column of the Jacobian is how the three offsets change along one
/// axis.
auto OffsetBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const double amount = arguments.settings[0];

    MovedSpace moved{p, Identity()};
    for (size_t row = 0; row < 3; ++row)
    {
        moved.position[row] += amount * arguments.offsets[row].value;
        for (size_t column = 0; column < 3; ++column)
            moved.jacobian[column][row] += amount * arguments.offsets[row].gradient[column];
    }
    return moved;
}

/// `x` wrapped into 0..period, or (mirrored) folded back and forth; `slope` is d(result)/dx.
auto RepeatAxis(double x, double period, bool mirror, double& slope) -> double
{
    slope = 1.0;
    if (period < kSmallest)
        return x;

    const double t = x / period;
    if (!mirror)
        return x - period * std::floor(t);

    const double wrapped = t - 2.0 * std::floor(t * 0.5);
    slope = -Sign(wrapped - 1.0);
    return period * (1.0 - std::abs(wrapped - 1.0));
}

auto RepeatBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const bool mirror = arguments.settings[3] > 0.5;

    MovedSpace moved{{}, Identity()};
    for (size_t axis = 0; axis < 3; ++axis)
    {
        const double period = arguments.settings[axis];
        double& slope = moved.jacobian[axis][axis];
        moved.position[axis] = RepeatAxis(p[axis], period, mirror, slope);
    }
    return moved;
}

/// (angle in turns * copies, distance from the z axis, z). On the axis itself the angle isn't
/// defined, so it's 0 there with no slope.
auto PolarBy(const SpaceArguments& arguments, const Vector& p) -> MovedSpace
{
    const double distance = std::hypot(p[0], p[1]);
    if (distance < 1e-6)
        return {{0.0, 0.0, p[2]}, Diagonal({0.0, 0.0, 1.0})};

    const double copies = arguments.settings[0] / kTurn;
    const double aroundSquared = copies / (distance * distance);

    MovedSpace moved{{copies * std::atan2(p[1], p[0]), distance, p[2]}, Identity()};
    moved.jacobian = {{{-aroundSquared * p[1], p[0] / distance, 0.0},
                       {aroundSquared * p[0], p[1] / distance, 0.0},
                       {0.0, 0.0, 1.0}}};
    return moved;
}

/// How far a corner of the periodic blend's cell blends in along each axis: smoothstep of t.
struct Blend {
    Vector weight{};
    Vector slope{}; //!< d(weight)/d(p), on the axis itself.
};

} // namespace

auto MoveSpace(SpaceOp op, const SpaceArguments& arguments, std::array<double, 3> p) -> MovedSpace
{
    switch (op)
    {
        case SpaceOp::Move:
            return MoveBy(arguments, p);
        case SpaceOp::Rotate:
            return RotateBy(arguments, p);
        case SpaceOp::Scale:
            return ScaleBy(arguments, p);
        case SpaceOp::Offset:
            return OffsetBy(arguments, p);
        case SpaceOp::Repeat:
            return RepeatBy(arguments, p);
        case SpaceOp::Polar:
            return PolarBy(arguments, p);
        case SpaceOp::Periodic:
            break;
    }
    return {p, Identity()};
}

namespace {

/// The blend of one corner (bit k of `corner` set: it's the lookup shifted back one period on axis
/// k).
auto CornerBlend(int corner, const Vector& smooth, const Vector& smoothSlope) -> Blend
{
    Blend blend;
    for (size_t axis = 0; axis < 3; ++axis)
    {
        const bool shifted = ((corner >> axis) & 1) != 0;
        blend.weight[axis] = shifted ? smooth[axis] : 1.0 - smooth[axis];
        blend.slope[axis] = (shifted ? 1.0 : -1.0) * smoothSlope[axis];
    }
    return blend;
}

} // namespace

auto PeriodicAt(const SpaceArguments& arguments,
                std::array<double, 3> p,
                const std::function<Dual(std::array<double, 3>)>& field) -> Dual
{
    Vector active{}, period{}, wrapped = p, smooth{}, smoothSlope{};
    for (size_t axis = 0; axis < 3; ++axis)
    {
        active[axis] = arguments.settings[axis] >= kSmallest ? 1.0 : 0.0;
        period[axis] = std::max(arguments.settings[axis], kSmallest);
        if (active[axis] == 0.0)
            continue;

        const double t = p[axis] / period[axis] - std::floor(p[axis] / period[axis]);
        wrapped[axis] = t * period[axis];
        smooth[axis] = t * t * (3.0 - 2.0 * t);
        smoothSlope[axis] = 6.0 * t * (1.0 - t) / period[axis];
    }

    Dual sum;
    for (int corner = 0; corner < 8; ++corner)
    {
        const Blend blend = CornerBlend(corner, smooth, smoothSlope);

        Vector at = wrapped;
        bool usesInactiveAxis = false;
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const bool shifted = ((corner >> axis) & 1) != 0;
            usesInactiveAxis = usesInactiveAxis || (shifted && active[axis] == 0.0);
            at[axis] -= shifted ? period[axis] : 0.0;
        }
        if (usesInactiveAxis)
            continue;

        const double weight = blend.weight[0] * blend.weight[1] * blend.weight[2];
        const Vector weightSlope{blend.slope[0] * blend.weight[1] * blend.weight[2],
                                 blend.weight[0] * blend.slope[1] * blend.weight[2],
                                 blend.weight[0] * blend.weight[1] * blend.slope[2]};

        const Dual copy = field(at);
        sum.value += weight * copy.value;
        for (size_t axis = 0; axis < 3; ++axis)
            sum.gradient[axis] += weight * copy.gradient[axis] + copy.value * weightSlope[axis];
    }
    return sum;
}

auto SpaceLipschitz(SpaceOp op,
                    double inputLipschitz,
                    const std::array<double, 3>& offsetLipschitz,
                    const std::array<double, 4>& settings) -> double
{
    constexpr double unbounded = std::numeric_limits<double>::infinity();
    if (inputLipschitz == 0.0)
        return 0.0; // constant, even where the move is wild

    switch (op)
    {
        case SpaceOp::Move:
        case SpaceOp::Rotate:
        case SpaceOp::Repeat:
            return inputLipschitz;
        case SpaceOp::Scale: {
            double largest = 0.0;
            for (size_t axis = 0; axis < 3; ++axis)
                largest = std::max(largest, 1.0 / std::abs(SafeScale(settings[axis])));
            return inputLipschitz * largest;
        }
        case SpaceOp::Offset: {
            const double pushed = offsetLipschitz[0] + offsetLipschitz[1] + offsetLipschitz[2];
            return inputLipschitz * (1.0 + std::abs(settings[0]) * pushed);
        }
        case SpaceOp::Periodic:
        case SpaceOp::Polar:
            return unbounded; // blends by the field's own value, or stretches without limit
    }
    return unbounded;
}

auto SpaceGlsl() -> const char*
{
    return R"(mat3 gvFieldTurnBy(vec3 degrees)
{
    vec3 r = degrees * 0.01745329251994;
    vec3 c = cos(r);
    vec3 s = sin(r);
    mat3 x = mat3(1.0, 0.0, 0.0, 0.0, c.x, s.x, 0.0, -s.x, c.x);
    mat3 y = mat3(c.y, 0.0, -s.y, 0.0, 1.0, 0.0, s.y, 0.0, c.y);
    mat3 z = mat3(c.z, s.z, 0.0, -s.z, c.z, 0.0, 0.0, 0.0, 1.0);
    return z * (y * x);
}
float gvFieldSafeScale(float s)
{
    if (abs(s) >= 1e-4)
        return s;
    return s < 0.0 ? -1e-4 : 1e-4;
}
float gvFieldRepeatAxis(float x, float period, bool mirror, out float slope)
{
    slope = 1.0;
    if (period < 1e-4)
        return x;
    float t = x / period;
    if (!mirror)
        return x - period * floor(t);
    float wrapped = t - 2.0 * floor(t * 0.5);
    slope = -sign(wrapped - 1.0);
    return period * (1.0 - abs(wrapped - 1.0));
}
vec3 gvFieldSpace(int kind, vec3 p, vec4 a, vec4 b, vec4 c, vec4 s, out mat3 j)
{
    j = mat3(1.0);
    if (kind == 0)
        return p - s.xyz;
    if (kind == 1)
    {
        j = transpose(gvFieldTurnBy(s.xyz));
        return j * p;
    }
    if (kind == 2)
    {
        vec3 k = vec3(1.0 / gvFieldSafeScale(s.x), 1.0 / gvFieldSafeScale(s.y),
                      1.0 / gvFieldSafeScale(s.z));
        j = mat3(k.x, 0.0, 0.0, 0.0, k.y, 0.0, 0.0, 0.0, k.z);
        return p * k;
    }
    if (kind == 3)
    {
        j = mat3(1.0) + s.x * mat3(a.y, b.y, c.y, a.z, b.z, c.z, a.w, b.w, c.w);
        return p + s.x * vec3(a.x, b.x, c.x);
    }
    if (kind == 4)
    {
        bool mirror = s.w > 0.5;
        float sx, sy, sz;
        vec3 q = vec3(gvFieldRepeatAxis(p.x, s.x, mirror, sx),
                      gvFieldRepeatAxis(p.y, s.y, mirror, sy),
                      gvFieldRepeatAxis(p.z, s.z, mirror, sz));
        j = mat3(sx, 0.0, 0.0, 0.0, sy, 0.0, 0.0, 0.0, sz);
        return q;
    }
    float distance = length(p.xy);
    if (distance < 1e-6)
    {
        j = mat3(0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 0.0, 1.0);
        return vec3(0.0, 0.0, p.z);
    }
    float copies = s.x / 6.28318530718;
    float aroundSquared = copies / (distance * distance);
    j = mat3(-aroundSquared * p.y, p.x / distance, 0.0,
             aroundSquared * p.x, p.y / distance, 0.0,
             0.0, 0.0, 1.0);
    return vec3(copies * atan(p.y, p.x), distance, p.z);
}
)";
}

auto SpaceFunctionsGlsl(const std::string& name, const std::string& field) -> std::string
{
    return "vec4 " + name +
           "_space(vec3 p, int kind, vec4 a, vec4 b, vec4 c, vec4 s)\n{\n"
           "    mat3 j;\n"
           "    vec3 q = gvFieldSpace(kind, p, a, b, c, s, j);\n"
           "    float blur = gvFieldBlur;\n"
           "    gvFieldBlur *= min(min(length(j[0]), length(j[1])), length(j[2]));\n"
           "    vec4 moved = " +
           field +
           "(q);\n"
           "    gvFieldBlur = blur;\n"
           "    return gvFieldPullBack(moved, j);\n}\n"
           "vec4 " +
           name +
           "_periodic(vec3 p, vec3 period)\n{\n"
           "    vec3 on = vec3(greaterThanEqual(period, vec3(1e-4)));\n"
           "    vec3 size = max(period, vec3(1e-4));\n"
           "    vec3 t = on * (p / size - floor(p / size));\n"
           "    vec3 wrapped = on * (t * size) + (1.0 - on) * p;\n"
           "    vec3 smoothed = t * t * (3.0 - 2.0 * t);\n"
           "    vec3 slope = on * 6.0 * t * (1.0 - t) / size;\n"
           "    vec4 sum = vec4(0.0);\n"
           "    for (int corner = 0; corner < 8; ++corner)\n    {\n"
           "        vec3 shifted = vec3(float(corner & 1), float((corner >> 1) & 1),\n"
           "                            float((corner >> 2) & 1));\n"
           "        if (any(greaterThan(shifted, on)))\n            continue;\n"
           "        vec3 weight = mix(1.0 - smoothed, smoothed, shifted);\n"
           "        vec3 weightSlope = (2.0 * shifted - 1.0) * slope;\n"
           "        vec3 weightGradient = vec3(weightSlope.x * weight.y * weight.z,\n"
           "                                   weight.x * weightSlope.y * weight.z,\n"
           "                                   weight.x * weight.y * weightSlope.z);\n"
           "        vec4 copy = " +
           field +
           "(wrapped - shifted * period);\n"
           "        float total = weight.x * weight.y * weight.z;\n"
           "        sum += vec4(0.0, copy.x * weightGradient) + total * copy;\n    }\n"
           "    return sum;\n}\n";
}

} // namespace gv::field

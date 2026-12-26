// The distance shapes in GLSL and on the CPU, line for line the same (FieldDistance.hpp).

#include "field/FieldDistance.hpp"

#include <algorithm>
#include <cmath>

namespace gv::field {

namespace {

using model::DistanceShape;
using Vector = std::array<double, 3>;

constexpr double kNoSide = -1e9; // further inside than anything: a side a shape doesn't have
constexpr Vector kAlongX{1.0, 0.0, 0.0};
constexpr Vector kAlongY{0.0, 1.0, 0.0};
constexpr Vector kAlongZ{0.0, 0.0, 1.0};

auto LengthOf(const Vector& v) -> double
{
    return std::sqrt(v[0] * v[0] + v[1] * v[1] + v[2] * v[2]);
}

auto FromCentre(const PlacedShape& placed, const Vector& p) -> Vector
{
    return {p[0] - placed.numbers[0], p[1] - placed.numbers[1], p[2] - placed.numbers[2]};
}

/// The shape's size `index`: the numbers after its centre.
auto SizeOf(const PlacedShape& placed, size_t index) -> double
{
    return std::max(placed.numbers[3 + index], 0.0);
}

/// `v` made 1 long, or `otherwise` where it's too short to have a direction.
auto DirectionOr(const Vector& v, const Vector& otherwise) -> Vector
{
    const double length = LengthOf(v);
    if (length < 1e-6)
        return otherwise;

    return {v[0] / length, v[1] / length, v[2] / length};
}

/// Which side of 0 `x` is on: 1 or -1, never 0.
auto SideOf(double x) -> double
{
    return x < 0.0 ? -1.0 : 1.0;
}

/// The distance to a corner whose sides `p` is `past` by (negative: inside that side), and its slope
/// for each side. Outside, that's to the nearest point of the corner; inside, to the nearest side.
auto PastSides(const Vector& past) -> Dual
{
    const double furthest = std::max(past[0], std::max(past[1], past[2]));

    Vector nearestSide = kAlongZ;
    if (past[0] == furthest)
        nearestSide = kAlongX;
    else if (past[1] == furthest)
        nearestSide = kAlongY;

    if (furthest <= 0.0)
        return {furthest, nearestSide};

    const Vector outside{std::max(past[0], 0.0), std::max(past[1], 0.0), std::max(past[2], 0.0)};
    return {LengthOf(outside), DirectionOr(outside, nearestSide)};
}

auto SphereAt(const PlacedShape& placed, const Vector& p) -> Dual
{
    const Vector from = FromCentre(placed, p);
    return {LengthOf(from) - SizeOf(placed, 0), DirectionOr(from, kAlongX)};
}

auto BoxAt(const PlacedShape& placed, const Vector& p) -> Dual
{
    const Vector from = FromCentre(placed, p);
    const Vector half{0.5 * SizeOf(placed, 0), 0.5 * SizeOf(placed, 1), 0.5 * SizeOf(placed, 2)};
    const double mostRounding = std::min(half[0], std::min(half[1], half[2]));
    const double rounding = std::min(SizeOf(placed, 3), mostRounding);

    // A rounded box is a smaller one, and all the space within `rounding` of it.
    Vector past{};
    for (size_t axis = 0; axis < 3; ++axis)
        past[axis] = std::abs(from[axis]) - (half[axis] - rounding);

    Dual box = PastSides(past);
    box.value -= rounding;
    for (size_t axis = 0; axis < 3; ++axis)
        box.gradient[axis] *= SideOf(from[axis]);
    return box;
}

/// Standing up, along y.
auto CylinderAt(const PlacedShape& placed, const Vector& p) -> Dual
{
    const Vector from = FromCentre(placed, p);
    const Vector fromAxis{from[0], 0.0, from[2]};
    const double pastSide = LengthOf(fromAxis) - SizeOf(placed, 0);
    const double pastEnd = std::abs(from[1]) - 0.5 * SizeOf(placed, 1);

    const Dual sides = PastSides({pastSide, pastEnd, kNoSide});
    const Vector outward = DirectionOr(fromAxis, kAlongX);
    return {sides.value,
            {outward[0] * sides.gradient[0], SideOf(from[1]) * sides.gradient[1],
             outward[2] * sides.gradient[0]}};
}

auto PlaneAt(const PlacedShape& placed, const Vector& p) -> Dual
{
    const auto& [x, y, z, along, unused1, unused2, unused3] = placed.numbers;
    const Vector facing = DirectionOr({x, y, z}, kAlongY);
    return {p[0] * facing[0] + p[1] * facing[1] + p[2] * facing[2] - along, facing};
}

struct ShapeMaths {
    const char* glsl; //!< Its helper's name in the prelude.
    Dual (*at)(const PlacedShape&, const Vector&);
};
/// By DistanceShape.
constexpr ShapeMaths kShapes[] = {
    {"gvSphereDistance", SphereAt},
    {"gvBoxDistance", BoxAt},
    {"gvCylinderDistance", CylinderAt},
    {"gvPlaneDistance", PlaneAt},
};
static_assert(std::size(kShapes) == static_cast<size_t>(DistanceShape::Plane) + 1);

} // namespace

auto DistanceAt(const PlacedShape& placed, std::array<double, 3> p) -> Dual
{
    return kShapes[static_cast<size_t>(placed.shape)].at(placed, p);
}

auto DistanceCallGlsl(DistanceShape shape, const std::array<std::string, 7>& numbers) -> std::string
{
    const auto& [x, y, z, a, b, c, d] = numbers;
    const std::string centre = "vec3(" + x + ", " + y + ", " + z + ")";
    const std::string sizes = "vec4(" + a + ", " + b + ", " + c + ", " + d + ")";

    const std::string helper = kShapes[static_cast<size_t>(shape)].glsl;
    return helper + "(p, " + centre + ", " + sizes + ")";
}

auto DistanceGlsl() -> const char*
{
    return R"(vec3 gvDirectionOr(vec3 v, vec3 otherwise)
{
    float len = length(v);
    return len < 1e-6 ? otherwise : v / len;
}
float gvSideOf(float x)
{
    return x < 0.0 ? -1.0 : 1.0;
}
vec4 gvPastSides(vec3 past)
{
    float furthest = max(past.x, max(past.y, past.z));
    vec3 nearestSide = vec3(0.0, 0.0, 1.0);
    if (past.x == furthest)
        nearestSide = vec3(1.0, 0.0, 0.0);
    else if (past.y == furthest)
        nearestSide = vec3(0.0, 1.0, 0.0);
    if (furthest <= 0.0)
        return vec4(furthest, nearestSide);
    vec3 outside = max(past, 0.0);
    return vec4(length(outside), gvDirectionOr(outside, nearestSide));
}
vec4 gvSphereDistance(vec3 p, vec3 centre, vec4 sizes)
{
    vec3 from = p - centre;
    return vec4(length(from) - max(sizes.x, 0.0), gvDirectionOr(from, vec3(1.0, 0.0, 0.0)));
}
vec4 gvBoxDistance(vec3 p, vec3 centre, vec4 sizes)
{
    vec3 from = p - centre;
    vec3 halfSize = 0.5 * max(sizes.xyz, 0.0);
    float rounding = clamp(sizes.w, 0.0, min(halfSize.x, min(halfSize.y, halfSize.z)));
    vec4 box = gvPastSides(abs(from) - (halfSize - rounding));
    vec3 side = vec3(gvSideOf(from.x), gvSideOf(from.y), gvSideOf(from.z));
    return vec4(box.x - rounding, box.yzw * side);
}
vec4 gvCylinderDistance(vec3 p, vec3 centre, vec4 sizes)
{
    vec3 from = p - centre;
    vec3 fromAxis = vec3(from.x, 0.0, from.z);
    float halfHeight = 0.5 * max(sizes.y, 0.0);
    float pastSide = length(fromAxis) - max(sizes.x, 0.0);
    vec4 sides = gvPastSides(vec3(pastSide, abs(from.y) - halfHeight, -1e9));
    vec3 slope = gvDirectionOr(fromAxis, vec3(1.0, 0.0, 0.0)) * sides.y;
    slope.y += sides.z * gvSideOf(from.y);
    return vec4(sides.x, slope);
}
vec4 gvPlaneDistance(vec3 p, vec3 facing, vec4 sizes)
{
    vec3 direction = gvDirectionOr(facing, vec3(0.0, 1.0, 0.0));
    return vec4(dot(p, direction) - sizes.x, direction);
}
)";
}

} // namespace gv::field

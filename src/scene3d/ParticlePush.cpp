// The GLSL that turns a field's slope into a push on particles (ParticlePush.hpp).

#include "scene3d/ParticlePush.hpp"

namespace gv::scene3d {

namespace {

// Swirling needs a second direction: the slope alone only says what to go round. The cross product
// of two fields' slopes flows round without gathering dots anywhere, whatever the two are. The
// second here is sin x + sin y + sin z, whose slope is gvAxisAt:
// - It never changes with time, so the flow is as steady as the field.
// - It leans every way equally over the scene, so the flow spreads evenly in 3D. One fixed axis
//   would keep each dot in a plane.
// - It works for any field. The same field looked up elsewhere, the other usual choice, gives a 2D
//   field a second slope in the same plane, so its dots would only move along Z; and costs twice.
// - On average a slope of 1 flows at 1: its mean square is 3/2, of which 2/3 is sideways.
constexpr const char* kPushGlsl = R"GLSL(
uniform mat4 uFieldPlace;
uniform mat3 uFieldBack;
uniform float uFieldAmount;
uniform bool uFieldSwirls;

vec3 gvAxisAt(vec3 place)
{
    return cos(place);
}

// By its bits: a compiler may take it that no number is infinite or NaN, and drop a plain test.
bool gvIsFinite(float number)
{
    return (floatBitsToUint(number) & 0x7f800000u) != 0x7f800000u;
}

// The slope where it's any use, no steeper than gvSteepestPush. One too steep to measure (its
// square is too big for a float) is no use either.
vec3 gvUsableSlope(vec3 slope)
{
    if (!gvIsFinite(slope.x) || !gvIsFinite(slope.y) || !gvIsFinite(slope.z))
        return vec3(0.0);

    float most = max(max(abs(slope.x), abs(slope.y)), abs(slope.z));
    if (most > 1e18)
        return vec3(0.0);

    float steepness = length(slope);
    return steepness > gvSteepestPush ? slope * (gvSteepestPush / steepness) : slope;
}

vec3 gvPushAt(vec3 position)
{
    if (uFieldAmount == 0.0)
        return vec3(0.0);

    vec3 place = (uFieldPlace * vec4(position, 1.0)).xyz;
    vec3 slope = gvUsableSlope(gvPush(place).yzw);
    vec3 push = uFieldSwirls ? cross(slope, gvAxisAt(place)) : -slope;
    return uFieldBack * (uFieldAmount * push);
}
)GLSL";

} // namespace

auto PushGlsl(const field::FieldProgram& program) -> std::string
{
    const std::string steepest =
        "const float gvSteepestPush = " + std::to_string(kSteepestPush) + ";\n";

    return field::Prelude() + field::FunctionGlsl(program, "gvPush") + steepest + kPushGlsl;
}

} // namespace gv::scene3d

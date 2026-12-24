// The GLSL that marches rays to field objects, put together from fixed parts and one small set of functions
// per object, and the numbers each object gives it (FieldSurfaces.hpp).

#include "scene3d/FieldSurfaces.hpp"

#include "scene3d/Geometry.hpp"

#include <cmath>

namespace gv::scene3d {

namespace {

// What one kind of object does with its field. "Near" is vec2(how far p is from the surface, negative inside,
// how far along the ray it's safe to go). The ray is in the object's own space, where it may be longer or
// shorter than 1: a step is still measured along the world's ray, so objects of any size share one march.
constexpr const char* kKindsGlsl = R"GLSL(
struct GvHit
{
    float t;     // how far along the ray
    int surface; // which object, or -1: none
};

uniform int uMaxSteps;
uniform vec3 uSurfaceEye[gvSurfaceCount]; // each object's SurfaceNumbers
uniform mat3 uSurfaceTurn[gvSurfaceCount];
uniform vec4 uSurfaceShape[gvSurfaceCount];
const float kFar = 1e9; // further than any ray goes

// The most the field changes per unit moved, for stepping: no more than `most`, its bound (negative: none).
// Rough fields' bounds are many times what they ever reach, so a guess from the slope here takes over then; if
// that steps into the surface, gvCrossing goes back to where the ray went in.
float gvSteepest(vec3 slope, float most)
{
    float guess = length(slope) * 2.0 + 0.5;
    return most >= 0.0 ? min(guess, most) : guess;
}

// The space where the field is below the level.
vec2 gvNearSolid(vec4 field, vec3 slope, vec3 ray, vec4 shape)
{
    float above = field.x - shape.x;
    float steepest = gvSteepest(field.yzw, shape.y);
    return vec2(above / max(length(slope), 1e-6), above / (steepest * length(ray) + 1e-6));
}
)GLSL";

// The march, the same for every kind and number of objects: gvNear and gvSlope choose between them.
constexpr const char* kMarchGlsl = R"GLSL(
// Halves [a, b] (outside every object at a, inside one at b) down to where the ray goes in.
float gvCrossing(vec3 from, vec3 ray, float a, float b)
{
    for (int i = 0; i < 8; ++i)
    {
        float m = 0.5 * (a + b);
        if (gvNear(from + ray * m, ray).x > 0.0)
            a = m;
        else
            b = m;
    }
    return b;
}

GvHit gvHitAt(vec3 from, vec3 ray, float t)
{
    return GvHit(t, gvNearest(from + ray * t, ray));
}

GvHit gvMarch(vec3 from, vec3 ray, float start, float end)
{
    float t = start;
    float last = start;
    vec2 near = vec2(kFar);
    for (int i = 0; i < uMaxSteps && t < end; ++i)
    {
        near = gvNear(from + ray * t, ray);
        if (near.x < 0.0)
            return gvHitAt(from, ray, gvCrossing(from, ray, last, t));
        if (near.x < 0.0004 * t)
            return gvHitAt(from, ray, t);
        last = t;
        t += max(near.y, 0.0002 * t + 0.001);
    }
    // Out of steps just off a surface, skimming along it: that's nearer the truth than a hole.
    if (t < end && near.x < 0.01 * last)
        return gvHitAt(from, ray, last);
    return GvHit(end, -1);
}

vec3 gvNormal(int surface, vec3 p)
{
    vec3 slope = gvSlope(surface, p);
    float steepness = length(slope);
    return steepness > 0.0 ? slope / steepness : vec3(0.0, 1.0, 0.0);
}
)GLSL";

constexpr const char* kRaysGlsl = R"GLSL(
uniform vec3 uForward, uRight, uUp;
uniform vec2 uLens;       // the picture's right and top edges, per unit forward
uniform vec2 uProjection; // the triangles' projection of depth: its scale, then its offset

vec3 gvRayThrough(vec2 at)
{
    vec2 off = (at * 2.0 - 1.0) * uLens;
    return normalize(uForward + off.x * uRight + off.y * uUp);
}

float gvForwardOfDepth(float depth)
{
    return uProjection.y / (depth * 2.0 - 1.0 + uProjection.x);
}

float gvDepthOfForward(float forward)
{
    return 0.5 * (uProjection.y / forward - uProjection.x) + 0.5;
}
)GLSL";

// What the march asks of field object K. Every K in it is replaced with the object's number.
constexpr const char* kObjectGlsl = R"GLSL(
vec4 gvFieldAtK(vec3 p)
{
    return gvFieldK(uSurfaceEye[K] + uSurfaceTurn[K] * p);
}
vec3 gvSlopeK(vec3 p)
{
    return gvFieldAtK(p).yzw * uSurfaceTurn[K];
}
vec2 gvNearK(vec3 p, vec3 ray)
{
    vec4 field = gvFieldAtK(p);
    return gvNearSolid(field, field.yzw * uSurfaceTurn[K], uSurfaceTurn[K] * ray, uSurfaceShape[K]);
}
)GLSL";

// Choosing between the objects: a line for each goes where its marker is.
constexpr const char* kChoosersGlsl = R"GLSL(
vec2 gvNear(vec3 p, vec3 ray)
{
    vec2 near = vec2(kFar);
    EACH_NEAR
    return near;
}
int gvNearest(vec3 p, vec3 ray)
{
    float off = kFar;
    float least = kFar;
    int nearest = 0;
    EACH_NEAREST
    return nearest;
}
vec3 gvSlope(int surface, vec3 p)
{
    EACH_SLOPE
    return vec3(0.0);
}
)GLSL";
constexpr const char* kNearLine = "near = min(near, gvNearK(p, ray));";
constexpr const char* kNearestLine =
    "off = gvNearK(p, ray).x; if (off < least) { least = off; nearest = K; }";
constexpr const char* kSlopeLine = "if (surface == K) return gvSlopeK(p);";

auto Replaced(std::string text, const std::string& what, const std::string& with) -> std::string
{
    for (size_t at = text.find(what); at != std::string::npos; at = text.find(what, at))
    {
        text.replace(at, what.size(), with);
        at += with.size();
    }
    return text;
}

/// `line` once for each of `count` objects, its Ks their numbers.
auto LineForEach(const char* line, size_t count) -> std::string
{
    std::string lines;
    for (size_t surface = 0; surface < count; ++surface)
        lines += Replaced(line, "K", std::to_string(surface)) + "\n    ";
    return lines;
}

auto ChoosersGlsl(size_t count) -> std::string
{
    std::string glsl = kChoosersGlsl;
    glsl = Replaced(glsl, "EACH_NEAREST", LineForEach(kNearestLine, count));
    glsl = Replaced(glsl, "EACH_NEAR", LineForEach(kNearLine, count));
    return Replaced(glsl, "EACH_SLOPE", LineForEach(kSlopeLine, count));
}

/// Field object `surface`'s field and the functions around it.
auto ObjectGlsl(const ObjectField& field, size_t surface) -> std::string
{
    const std::string k = std::to_string(surface);
    return field::FunctionGlsl(field.program, "gvField" + k) + Replaced(kObjectGlsl, "K", k);
}

/// The bound as the shader takes it: negative when there's no useful one.
auto SteepestOf(const field::DistanceBound& bound) -> float
{
    const bool isUseful = std::isfinite(bound.lipschitz) && bound.lipschitz < 1e6;
    return isUseful ? static_cast<float>(bound.lipschitz) : -1.0f;
}

} // namespace

auto FieldObjectsOf(const Scene& scene) -> std::vector<const DrawnObject*>
{
    std::vector<const DrawnObject*> made;
    for (const DrawnObject& object : scene.objects)
    {
        if (object.field)
            made.push_back(&object);
    }
    return made;
}

auto SurfacesGlsl(const std::vector<DrawnObject>& objects) -> std::string
{
    std::string each;
    size_t count = 0;
    for (const DrawnObject& object : objects)
    {
        if (object.field)
            each += ObjectGlsl(*object.field, count++);
    }

    if (count == 0)
        return {};

    const std::string howMany = "const int gvSurfaceCount = " + std::to_string(count) + ";\n";
    return field::Prelude() + howMany + kKindsGlsl + each + ChoosersGlsl(count) + kMarchGlsl;
}

auto RaysGlsl() -> const char*
{
    return kRaysGlsl;
}

auto FieldUniformName(size_t surface) -> std::string
{
    return "gvField" + std::to_string(surface) + "_u";
}

auto SurfaceNumbersOf(const DrawnObject& object, Vec3 eye) -> SurfaceNumbers
{
    constexpr float kNowhere = -1e30f; // no field is ever below this
    const auto inverse = Inverse(object.transform);
    if (!object.field || !inverse)
        return {.shape = {kNowhere, 0.0f, 0.0f, 0.0f}};

    SurfaceNumbers numbers;
    // How far the camera is from the object first: far out, both are large and nearly the same.
    const Matrix& to = object.transform;
    numbers.eye = DirectionThrough(*inverse, {eye[0] - to[12], eye[1] - to[13], eye[2] - to[14]});
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            numbers.turn[column * 3 + row] = (*inverse)[column * 4 + row];
    }

    const auto bound = field::Bound(object.field->program, object.field->uniforms);
    numbers.shape = {object.field->level, SteepestOf(bound), 0.0f, 0.0f};
    return numbers;
}

} // namespace gv::scene3d

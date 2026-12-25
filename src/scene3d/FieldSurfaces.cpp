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
uniform vec3 uSurfaceColour[gvSurfaceCount]; // a ground's: at its low height
uniform vec3 uGroundHigh[gvSurfaceCount];
uniform vec3 uGroundSteep[gvSurfaceCount];
uniform vec3 uGroundHeights[gvSurfaceCount]; // the low height, the high one, then how steep is steep
const float kFar = 1e9; // further than any ray goes
uniform float uPixelSize; // how much of the world a pixel covers, per unit away; 0 draws all detail anywhere

// Keeps an object's field from drawing detail too small to see at p. `turn` is how the object shrinks space.
void gvBlurFieldAt(vec3 p, mat3 turn)
{
    gvFieldBlur = uPixelSize * length(p) * min(min(length(turn[0]), length(turn[1])), length(turn[2]));
}

// The most the field changes per unit moved, for stepping: no more than `most`, its bound (negative: none).
// Rough fields' bounds are many times what they ever reach, so a guess from the slope here takes over then; if
// that steps into the surface, gvCrossing goes back to where the ray went in.
float gvSteepest(vec3 slope, float most)
{
    float guess = length(slope) * 1.5 + 0.3;
    return most >= 0.0 ? min(guess, most) : guess;
}

// The space where the field is below the level.
vec2 gvNearSolid(vec4 field, vec3 slope, vec3 ray, vec4 shape)
{
    float above = field.x - shape.x;
    float steepest = gvSteepest(field.yzw, shape.y);
    return vec2(above / max(length(slope), 1e-6), above / (steepest * length(ray) + 1e-6));
}

// Endless ground. A height isn't a distance: how fast the gap below p closes depends on how level the ray is.
// `ground` is the height there, then its slope along x and z.
vec2 gvNearGround(vec3 p, vec3 ground, vec3 slope, vec3 ray, vec4 shape)
{
    float above = p.y - ground.x;
    float steepest = gvSteepest(vec3(ground.yz, 0.0), shape.y);
    float closing = abs(ray.y) + steepest * length(ray.xz);
    return vec2(above / max(length(slope), 1e-6), above / (closing + 1e-4));
}

// Above the highest the ground reaches there's nothing to look up: straight to where the ray comes below that.
vec2 gvAboveGround(vec3 p, vec3 ray, float ceiling)
{
    return vec2(kFar, ray.y < 0.0 ? (p.y - ceiling) / -ray.y : kFar);
}

vec3 gvGroundColour(float height, vec3 normal, vec3 low, vec3 high, vec3 steep, vec3 heights)
{
    float span = heights.y - heights.x;
    float k = span != 0.0 ? clamp((height - heights.x) / span, 0.0, 1.0) : step(heights.x, height);
    float steepness = acos(clamp(normal.y, 0.0, 1.0)) / 1.5707963;
    float isSteep = smoothstep(heights.z - 0.05, heights.z + 0.05, steepness);
    return mix(mix(low, high, k), steep, isSteep);
}
)GLSL";

// The march, the same for every kind and number of objects: gvNear and gvSlope choose between them. Each
// object is marched by itself, so a ray takes small steps only near the one it's asking, and asks no other.
constexpr const char* kMarchGlsl = R"GLSL(
// Halves [a, b] (outside the object at a, inside it at b) down to where the ray goes in.
float gvCrossing(int surface, vec3 from, vec3 ray, float a, float b)
{
    for (int i = 0; i < 8; ++i)
    {
        float m = 0.5 * (a + b);
        if (gvNear(surface, from + ray * m, ray).x > 0.0)
            a = m;
        else
            b = m;
    }
    return b;
}

// How far along the ray one object is; `end` if it isn't before that.
float gvMarchTo(int surface, vec3 from, vec3 ray, float start, float end)
{
    float t = start;
    float last = start;
    vec2 near = vec2(kFar);
    for (int i = 0; i < uMaxSteps && t < end; ++i)
    {
        near = gvNear(surface, from + ray * t, ray);
        if (near.x < 0.0)
            return gvCrossing(surface, from, ray, last, t);
        if (near.x < 0.0004 * t)
            return t;
        last = t;
        t += max(near.y, 0.0002 * t + 0.001);
    }
    // Out of steps just off a surface, skimming along it: that's nearer the truth than a hole.
    if (t < end && near.x < 0.01 * last)
        return last;
    return end;
}

GvHit gvMarch(vec3 from, vec3 ray, float start, float end)
{
    GvHit hit = GvHit(end, -1);
    for (int surface = 0; surface < gvSurfaceCount; ++surface)
    {
        float t = gvMarchTo(surface, from, ray, start, hit.t);
        if (t < hit.t)
            hit = GvHit(t, surface);
    }
    return hit;
}

vec3 gvNormal(int surface, vec3 p)
{
    vec3 slope = gvSlope(surface, p);
    float steepness = length(slope);
    return steepness > 0.0 ? slope / steepness : vec3(0.0, 1.0, 0.0);
}

uniform int uShadowSteps;
uniform float uShadowSoftness;

// How much of the light one object lets past. A ray that only just misses it on its way to the light is partly
// shaded: the nearer the miss, for how far along it is, the darker.
float gvPast(int surface, vec3 from, vec3 toLight, float off, float reach)
{
    float sharpness = 1.0 / max(uShadowSoftness, 0.005);
    float seen = 1.0;
    float t = off;
    for (int i = 0; i < uShadowSteps && t < reach; ++i)
    {
        vec2 near = gvNear(surface, from + toLight * t, toLight);
        if (near.x <= 0.0)
            return 0.0;
        seen = min(seen, sharpness * near.x / t);
        t += max(near.y, 0.03 * t + off);
    }
    return seen * seen * (3.0 - 2.0 * seen);
}

float gvShadow(vec3 p, vec3 normal, vec3 toLight, float reach)
{
    float off = 0.002 * length(p) + 0.002; // clear of the surface it starts on, further where p is less exact
    float seen = 1.0;
    for (int surface = 0; surface < gvSurfaceCount && seen > 0.0; ++surface)
        seen = min(seen, gvPast(surface, p + normal * off, toLight, off, reach));
    return seen;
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

// What the march and shading ask of field object K. Every K is replaced with the object's number.
constexpr const char* kSolidGlsl = R"GLSL(
vec4 gvFieldAtK(vec3 p)
{
    gvBlurFieldAt(p, uSurfaceTurn[K]);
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
vec3 gvColourK(vec3 p, vec3 normal)
{
    return uSurfaceColour[K];
}
)GLSL";

constexpr const char* kGroundGlsl = R"GLSL(
vec3 gvOwnPointK(vec3 p)
{
    return uSurfaceEye[K] + uSurfaceTurn[K] * p;
}
vec3 gvHeightK(vec3 p, vec3 own)
{
    gvBlurFieldAt(p, uSurfaceTurn[K]);
    return gvFieldK(vec3(own.x, own.z, 0.0)).xyz * uSurfaceShape[K].x;
}
vec3 gvSlopeK(vec3 p)
{
    vec3 ground = gvHeightK(p, gvOwnPointK(p));
    return vec3(-ground.y, 1.0, -ground.z) * uSurfaceTurn[K];
}
vec2 gvNearK(vec3 p, vec3 ray)
{
    vec3 own = gvOwnPointK(p);
    vec3 ownRay = uSurfaceTurn[K] * ray;
    if (own.y > uSurfaceShape[K].z)
        return gvAboveGround(own, ownRay, uSurfaceShape[K].z);
    vec3 ground = gvHeightK(p, own);
    vec3 slope = vec3(-ground.y, 1.0, -ground.z) * uSurfaceTurn[K];
    return gvNearGround(own, ground, slope, ownRay, uSurfaceShape[K]);
}
vec3 gvColourK(vec3 p, vec3 normal)
{
    return gvGroundColour(gvOwnPointK(p).y, normal, uSurfaceColour[K], uGroundHigh[K], uGroundSteep[K],
                          uGroundHeights[K]);
}
)GLSL";

// Choosing between the objects: a line for each goes where its marker is.
constexpr const char* kChoosersGlsl = R"GLSL(
vec2 gvNear(int surface, vec3 p, vec3 ray)
{
    EACH_NEAR
    return vec2(kFar);
}
vec3 gvSlope(int surface, vec3 p)
{
    EACH_SLOPE
    return vec3(0.0);
}
vec3 gvColour(int surface, vec3 p, vec3 normal)
{
    EACH_COLOUR
    return vec3(0.0);
}
)GLSL";
constexpr const char* kNearLine = "if (surface == K) return gvNearK(p, ray);";
constexpr const char* kSlopeLine = "if (surface == K) return gvSlopeK(p);";
constexpr const char* kColourLine = "if (surface == K) return gvColourK(p, normal);";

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
    glsl = Replaced(glsl, "EACH_NEAR", LineForEach(kNearLine, count));
    glsl = Replaced(glsl, "EACH_SLOPE", LineForEach(kSlopeLine, count));
    return Replaced(glsl, "EACH_COLOUR", LineForEach(kColourLine, count));
}

/// Field object `surface`'s field and the functions around it.
auto ObjectGlsl(const ObjectField& field, size_t surface) -> std::string
{
    const std::string k = std::to_string(surface);
    const char* around = field.ground ? kGroundGlsl : kSolidGlsl;
    return field::FunctionGlsl(field.program, "gvField" + k) + Replaced(around, "K", k);
}

/// The most `field`'s numbers change per unit moved, times `scale`; negative when there's no useful limit.
auto SteepestOf(const ObjectField& field, float scale) -> float
{
    const double most = field::Bound(field.program, field.uniforms).lipschitz * std::abs(scale);
    const bool isUseful = std::isfinite(most) && most < 1e6;
    return isUseful ? static_cast<float>(most) : -1.0f;
}

/// A point nearer the object's origin where `field` is the same as at `point`, if it repeats: there a float
/// is as fine as it gets.
auto NearestLike(const ObjectField& field, WorldPoint point) -> Vec3
{
    std::array<double, 3> period = field::PeriodOf(field.program, field.uniforms);
    if (field.ground) // the field's x and y are its x and z
        period = {period[0], 0.0, period[1]};

    for (size_t axis = 0; axis < 3; ++axis)
    {
        const bool repeats = period[axis] > 0.0 && std::isfinite(period[axis]);
        if (repeats)
            point[axis] = std::remainder(point[axis], period[axis]);
    }
    return Rounded(point);
}

auto ShapeOf(const ObjectField& field) -> std::array<float, 4>
{
    if (!field.ground)
        return {field.level, SteepestOf(field, 1.0f), 0.0f, 0.0f};

    const float scale = field.ground->heightScale;
    return {scale, SteepestOf(field, scale), field.ground->ceiling, 0.0f};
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

auto SurfaceNumbersOf(const DrawnObject& object, WorldPoint eye) -> SurfaceNumbers
{
    constexpr float kNowhere = -1e30f; // below any field's number, and any ground's ceiling
    const auto inverse = Inverse(object.transform);
    if (!object.field || !inverse)
        return {.shape = {kNowhere, 0.0f, kNowhere, 0.0f}};

    SurfaceNumbers numbers;
    // How far the camera is from the object first: far out, both are large and nearly the same.
    const Matrix& to = object.transform;
    const WorldPoint off{eye[0] - to[12], eye[1] - to[13], eye[2] - to[14]};
    numbers.eye = NearestLike(*object.field, DirectionThrough(*inverse, off));
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            numbers.turn[column * 3 + row] = (*inverse)[column * 4 + row];
    }

    numbers.shape = ShapeOf(*object.field);
    return numbers;
}

} // namespace gv::scene3d

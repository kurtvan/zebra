// A Raymarch node's camera, rays and sun, its landscape shader, and the shader's settings each frame
// (FieldTerrain.hpp).

#include "engine/FieldTerrain.hpp"

#include "scene3d/Geometry.hpp"

#include <cmath>
#include <numbers>

namespace gv::engine {

namespace {

auto Radians(float degrees) -> float
{
    return degrees * std::numbers::pi_v<float> / 180.0f;
}

/// The unit direction `turn` degrees round from -z (clockwise seen from above) and `tilt` degrees up: as a
/// Camera looks and a Light's sun shines from.
auto DirectionOf(float turn, float tilt) -> Vec3
{
    return scene3d::Forward(scene3d::CameraView{.turn = turn, .tilt = tilt});
}

// Marching tuned for a height: it isn't a true distance, so each step is the height above the ground over how
// fast the gap can close along the ray, slower on steep ground; a step that lands below the ground is halved
// back to the crossing, so sharp hills get no holes. Normals come from the field's exact gradient.
constexpr const char* kTerrainMain = R"GLSL(
uniform vec3 uEye, uForward, uRight, uUp, uToSun, uSun, uSky, uLow, uHigh, uSteep;
uniform vec2 uLens;    // the picture's right and top edges, per unit forward
uniform vec2 uHeights; // the heights the colour goes from uLow to uHigh over
uniform float uHeightScale, uCeiling, uMaxDistance, uFog, uSteepness;
uniform float uSteepest; // the field's bound on the slope; negative: none
uniform int uMaxSteps;
in vec2 vUv;
out vec4 fragColour;

// The ground's height below p, and its slope along world x and z.
vec3 gvGround(vec3 p)
{
    vec4 f = gvField(vec3(p.x, p.z, 0.0));
    return vec3(f.x, f.y, f.z) * uHeightScale;
}

// How far along `ray` it's safe to go from a point `above` the ground whose slope is ground.yz.
float gvSafeStep(vec3 ray, vec3 ground, float above)
{
    float slope = length(ground.yz) * 2.0 + 0.5;
    if (uSteepest >= 0.0)
        slope = min(slope, uSteepest);
    return above / (abs(ray.y) + slope * length(ray.xz) + 1e-4);
}

// Halves [a, b] (above the ground at a, below at b) down to where the ray crosses it.
float gvCrossing(vec3 eye, vec3 ray, float a, float b)
{
    for (int i = 0; i < 8; ++i)
    {
        float m = 0.5 * (a + b);
        vec3 p = eye + ray * m;
        if (p.y > gvGround(p).x)
            a = m;
        else
            b = m;
    }
    return 0.5 * (a + b);
}

// How far along `ray` it meets the ground, or -1 for sky.
float gvMarch(vec3 eye, vec3 ray)
{
    float t = 0.0;
    if (eye.y > uCeiling) // start where the ground can be
    {
        if (ray.y >= 0.0)
            return -1.0;
        t = (eye.y - uCeiling) / -ray.y;
    }
    float last = t;
    for (int i = 0; i < uMaxSteps && t < uMaxDistance; ++i)
    {
        vec3 p = eye + ray * t;
        if (p.y > uCeiling && ray.y >= 0.0)
            return -1.0;
        vec3 ground = gvGround(p);
        float above = p.y - ground.x;
        if (above < 0.0)
            return gvCrossing(eye, ray, last, t);
        if (above < 0.0004 * t)
            return t;
        last = t;
        t += max(gvSafeStep(ray, ground, above), 0.0002 * t + 0.001);
    }
    return -1.0;
}

// The ground's colour at p, from its height and how steep it is.
vec3 gvAlbedo(vec3 p, vec3 normal)
{
    float span = uHeights.y - uHeights.x;
    float k = span != 0.0 ? clamp((p.y - uHeights.x) / span, 0.0, 1.0) : step(uHeights.x, p.y);
    float steep = acos(clamp(normal.y, 0.0, 1.0)) / 1.5707963;
    return mix(mix(uLow, uHigh, k), uSteep, smoothstep(uSteepness - 0.05, uSteepness + 0.05, steep));
}

// The ground seen `t` along `ray` at p: lit by the sun and the sky, fading into the fog.
vec3 gvShade(vec3 p, float t)
{
    vec3 ground = gvGround(p);
    vec3 normal = normalize(vec3(-ground.y, 1.0, -ground.z));
    vec3 light = uSun * max(dot(normal, uToSun), 0.0) + uSky * (0.35 + 0.15 * normal.y);
    return mix(gvAlbedo(p, normal) * light, uSky, 1.0 - exp(-uFog * t));
}

void main()
{
    vec2 at = vUv * 2.0 - 1.0;
    vec3 ray = normalize(uForward + at.x * uLens.x * uRight + at.y * uLens.y * uUp);
    float t = gvMarch(uEye, ray);
    vec3 colour = t < 0.0 ? uSky : gvShade(uEye + ray * t, t);
    fragColour = vec4(clamp(colour, 0.0, 1.0), 1.0);
}
)GLSL";

} // namespace

auto TerrainViewOf(const model::RaymarchParams& terrain, float travelled, float aspect) -> TerrainView
{
    const float turn = Radians(terrain.turn), tilt = Radians(terrain.tilt);
    TerrainView view;
    // It flies level: tilting down to look at the ground doesn't fly it into the ground.
    view.eye = {terrain.x + std::sin(turn) * travelled, terrain.y, terrain.z - std::cos(turn) * travelled};
    view.forward = DirectionOf(terrain.turn, terrain.tilt);
    view.right = {std::cos(turn), 0.0f, std::sin(turn)};
    view.up = {-std::sin(turn) * std::sin(tilt), std::cos(tilt), std::cos(turn) * std::sin(tilt)};
    const float half = std::tan(Radians(terrain.fieldOfView) * 0.5f);
    view.lens = {half * aspect, half};
    view.toSun = DirectionOf(terrain.sunTurn, terrain.sunTilt);
    return view;
}

auto RayThrough(const TerrainView& view, float u, float v) -> Vec3
{
    const float across = (u * 2.0f - 1.0f) * view.lens[0], upward = (v * 2.0f - 1.0f) * view.lens[1];
    Vec3 ray{};
    for (size_t i = 0; i < 3; ++i)
        ray[i] = view.forward[i] + across * view.right[i] + upward * view.up[i];
    const float length = std::sqrt(ray[0] * ray[0] + ray[1] * ray[1] + ray[2] * ray[2]);
    for (float& each : ray)
        each /= length;
    return ray;
}

auto SteepestSlope(const field::DistanceBound& bound, float heightScale) -> float
{
    const double slope = bound.lipschitz * std::abs(static_cast<double>(heightScale));
    return std::isfinite(slope) && slope < 1e6 ? static_cast<float>(slope) : -1.0f;
}

auto TerrainMainGlsl() -> const char*
{
    return kTerrainMain;
}

void SetTerrainUniforms(GLuint program, const FieldStep& step, int width, int height, float travelled)
{
    const auto at = [&](const char* name) { return glGetUniformLocation(program, name); };
    const auto vec3 = [&](const char* name, const Vec3& v) { glUniform3f(at(name), v[0], v[1], v[2]); };
    const model::RaymarchParams terrain = step.terrain.value_or(model::RaymarchParams{});
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    const TerrainView view = TerrainViewOf(terrain, travelled, aspect);
    vec3("uEye", view.eye);
    vec3("uForward", view.forward);
    vec3("uRight", view.right);
    vec3("uUp", view.up);
    glUniform2f(at("uLens"), view.lens[0], view.lens[1]);
    glUniform1f(at("uHeightScale"), terrain.heightScale);
    glUniform1f(at("uCeiling"), terrain.ceiling);
    glUniform1f(at("uSteepest"), SteepestSlope(field::Bound(step.program, step.uniforms), terrain.heightScale));
    glUniform1i(at("uMaxSteps"), static_cast<int>(std::lround(terrain.maxSteps)));
    glUniform1f(at("uMaxDistance"), terrain.maxDistance);
    vec3("uToSun", view.toSun);
    const float strength = terrain.sunStrength;
    vec3("uSun", {terrain.sunRed * strength, terrain.sunGreen * strength, terrain.sunBlue * strength});
    vec3("uSky", {terrain.skyRed, terrain.skyGreen, terrain.skyBlue});
    glUniform1f(at("uFog"), terrain.fog);
    glUniform2f(at("uHeights"), terrain.low, terrain.high);
    vec3("uLow", {terrain.lowRed, terrain.lowGreen, terrain.lowBlue});
    vec3("uHigh", {terrain.highRed, terrain.highGreen, terrain.highBlue});
    vec3("uSteep", {terrain.steepRed, terrain.steepGreen, terrain.steepBlue});
    glUniform1f(at("uSteepness"), terrain.steepness);
}

} // namespace gv::engine

// A Raymarch node's camera, rays and sun, its landscape shader, and the shader's settings each frame
// (FieldTerrain.hpp).

#include "engine/FieldTerrain.hpp"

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

// The ground the shared march found, lit by the sun and the sky, fading into the fog.
constexpr const char* kTerrainMain = R"GLSL(
uniform vec3 uToSun, uSun, uSky;
uniform float uMaxDistance, uFog;
in vec2 vUv;
out vec4 fragColour;

vec3 gvShade(GvHit hit, vec3 p)
{
    vec3 normal = gvNormal(hit.surface, p);
    vec3 light = uSun * max(dot(normal, uToSun), 0.0) + uSky * (0.35 + 0.15 * normal.y);
    return mix(gvColour(hit.surface, p, normal) * light, uSky, 1.0 - exp(-uFog * hit.t));
}

void main()
{
    vec3 ray = gvRayThrough(vUv);
    GvHit hit = gvMarch(vec3(0.0), ray, 0.0, uMaxDistance);
    vec3 colour = hit.surface < 0 ? uSky : gvShade(hit, ray * hit.t);
    fragColour = vec4(clamp(colour, 0.0, 1.0), 1.0);
}
)GLSL";

/// The ground `step`'s field and settings make, for the shared march.
auto GroundOf(const model::RaymarchParams& terrain, const FieldStep& step) -> scene3d::DrawnObject
{
    scene3d::DrawnObject object;
    object.field = scene3d::ObjectField{.program = step.program, .uniforms = step.uniforms};
    object.field->ground = scene3d::GroundSurface{
        .heightScale = terrain.heightScale,
        .ceiling = terrain.ceiling,
        .low = terrain.low,
        .high = terrain.high,
        .lowColour = {terrain.lowRed, terrain.lowGreen, terrain.lowBlue},
        .highColour = {terrain.highRed, terrain.highGreen, terrain.highBlue},
        .steepColour = {terrain.steepRed, terrain.steepGreen, terrain.steepBlue},
        .steepness = terrain.steepness};
    return object;
}

} // namespace

auto TerrainViewOf(const model::RaymarchParams& terrain, float travelled, float aspect)
    -> TerrainView
{
    const scene3d::CameraView camera{.turn = terrain.turn,
                                     .tilt = terrain.tilt,
                                     .fieldOfView = terrain.fieldOfView};
    const float turn = Radians(terrain.turn);
    TerrainView view;
    // It flies level: tilting down to look at the ground doesn't fly it into the ground.
    view.eye = {terrain.x + std::sin(turn) * travelled, terrain.y,
                terrain.z - std::cos(turn) * travelled};
    view.rays =
        scene3d::RaysOf(scene3d::ViewMatrix(camera, {}), scene3d::ProjectionMatrix(camera, aspect));
    view.toSun = DirectionOf(terrain.sunTurn, terrain.sunTilt);
    return view;
}

auto TerrainGlsl(const field::FieldProgram& program) -> std::string
{
    FieldStep step;
    step.program = program;
    return scene3d::SurfacesGlsl({GroundOf({}, step)}) + scene3d::RaysGlsl();
}

auto TerrainMainGlsl() -> const char*
{
    return kTerrainMain;
}

TerrainUniforms::TerrainUniforms(GLuint program)
    : m_rays(program)
    , m_ground(program)
    , m_maxSteps(glGetUniformLocation(program, "uMaxSteps"))
    , m_maxDistance(glGetUniformLocation(program, "uMaxDistance"))
    , m_toSun(glGetUniformLocation(program, "uToSun"))
    , m_sun(glGetUniformLocation(program, "uSun"))
    , m_sky(glGetUniformLocation(program, "uSky"))
    , m_fog(glGetUniformLocation(program, "uFog"))
{
}

void TerrainUniforms::Set(const FieldStep& step, int width, int height, float travelled) const
{
    const model::RaymarchParams terrain = step.terrain.value_or(model::RaymarchParams{});
    const float aspect = height > 0 ? static_cast<float>(width) / static_cast<float>(height) : 1.0f;
    const TerrainView view = TerrainViewOf(terrain, travelled, aspect);

    const scene3d::DrawnObject ground = GroundOf(terrain, step);
    m_rays.Set(view.rays);
    m_ground.Set({&ground}, {view.eye[0], view.eye[1], view.eye[2]});
    glUniform1i(m_maxSteps, static_cast<int>(std::lround(terrain.maxSteps)));
    glUniform1f(m_maxDistance, terrain.maxDistance);

    const float strength = terrain.sunStrength;
    glUniform3fv(m_toSun, 1, view.toSun.data());
    glUniform3f(m_sun, terrain.sunRed * strength, terrain.sunGreen * strength,
                terrain.sunBlue * strength);
    glUniform3f(m_sky, terrain.skyRed, terrain.skyGreen, terrain.skyBlue);
    glUniform1f(m_fog, terrain.fog);
}

} // namespace gv::engine

// The Camera's lights in GLSL, and setting them on a program (Lighting.hpp).

#include "scene3d/Lighting.hpp"

#include <algorithm>
#include <array>

namespace gv::scene3d {

namespace {

constexpr const char* kLighting = R"GLSL(
const int kMaxLights = 8; // scene3d::kMaxLights
const float kAmbient = 0.15;
uniform int uLightCount;
uniform int uLightKind[kMaxLights];    // 0: sun, 1: point
uniform vec3 uLightColour[kMaxLights];
uniform vec3 uLightVector[kMaxLights]; // sun: towards it; point: where it is

vec3 gvLight(vec3 at, vec3 normal)
{
    vec3 light = vec3(kAmbient);
    for (int i = 0; i < kMaxLights; ++i)
    {
        if (i >= uLightCount)
            break;
        vec3 toLight = uLightVector[i];
        float falloff = 1.0;
        if (uLightKind[i] == 1)
        {
            vec3 offset = uLightVector[i] - at;
            float distance = length(offset);
            toLight = offset / max(distance, 1e-4);
            falloff = 1.0 / (1.0 + 0.05 * distance * distance);
        }
        light += uLightColour[i] * max(dot(normal, toLight), 0.0) * falloff;
    }
    return light;
}
)GLSL";
static_assert(kMaxLights == 8, "the shader says so too");

} // namespace

auto LightingGlsl() -> const char*
{
    return kLighting;
}

LightUniforms::LightUniforms(GLuint program)
    : m_count(glGetUniformLocation(program, "uLightCount"))
    , m_kind(glGetUniformLocation(program, "uLightKind[0]"))
    , m_colour(glGetUniformLocation(program, "uLightColour[0]"))
    , m_vector(glGetUniformLocation(program, "uLightVector[0]"))
{
}

void LightUniforms::Set(const std::vector<SceneLight>& lights, Vec3 origin) const
{
    const size_t count = std::min(lights.size(), static_cast<size_t>(kMaxLights));
    std::array<GLint, kMaxLights> kinds{};
    std::array<Vec3, kMaxLights> colours{};
    std::array<Vec3, kMaxLights> vectors{};

    for (size_t i = 0; i < count; ++i)
    {
        const SceneLight& light = lights[i];
        const bool isSun = light.kind == model::LightKind::Sun;
        kinds[i] = isSun ? 0 : 1;
        colours[i] = light.colour;
        vectors[i] = light.direction;
        for (size_t axis = 0; axis < 3 && !isSun; ++axis)
            vectors[i][axis] = light.position[axis] - origin[axis];
    }

    glUniform1i(m_count, static_cast<GLint>(count));
    glUniform1iv(m_kind, kMaxLights, kinds.data());
    glUniform3fv(m_colour, kMaxLights, colours.front().data());
    glUniform3fv(m_vector, kMaxLights, vectors.front().data());
}

} // namespace gv::scene3d

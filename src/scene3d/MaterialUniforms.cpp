// A Material's look in GLSL, and setting it on a program (MaterialUniforms.hpp).

#include "scene3d/MaterialUniforms.hpp"

namespace gv::scene3d {

namespace {

constexpr const char* kMaterial = R"GLSL(
uniform vec3 uColour;
uniform float uGlow;
uniform bool uUnlit;

vec3 gvSurface(vec3 light)
{
    return uColour * ((uUnlit ? vec3(1.0) : light) + uGlow);
}
)GLSL";

} // namespace

auto MaterialGlsl() -> const char*
{
    return kMaterial;
}

MaterialUniforms::MaterialUniforms(GLuint program)
    : m_colour(glGetUniformLocation(program, "uColour"))
    , m_glow(glGetUniformLocation(program, "uGlow"))
    , m_unlit(glGetUniformLocation(program, "uUnlit"))
{
}

void MaterialUniforms::Set(const Material& material) const
{
    glUniform3fv(m_colour, 1, material.colour.data());
    glUniform1f(m_glow, material.glow);
    glUniform1i(m_unlit, material.unlit ? 1 : 0);
}

} // namespace gv::scene3d

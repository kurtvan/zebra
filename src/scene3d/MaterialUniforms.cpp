// A Material's look in GLSL, and setting it on a program (MaterialUniforms.hpp).

#include "scene3d/MaterialUniforms.hpp"

#include <OpenGL/gl3ext.h>

namespace gv::scene3d {

namespace {

constexpr const char* kMaterial = R"GLSL(
uniform vec3 uColour;
uniform float uGlow;
uniform bool uUnlit;
uniform bool uHasPicture;
uniform sampler2D uPicture;
uniform vec2 uTile;
uniform vec2 uOffset;

vec3 gvSurface(vec3 light, vec2 uv)
{
    vec3 colour = uColour;
    if (uHasPicture)
    {
        vec4 texel = texture(uPicture, uv * uTile - uOffset);
        colour *= mix(vec3(1.0), texel.rgb, texel.a);
    }
    return colour * ((uUnlit ? vec3(1.0) : light) + uGlow);
}
)GLSL";

/// Reads a picture past its edges as if it repeated, and from its mipmaps when it's small, along the
/// slant of a floor too: without these it flickers.
auto MakePictureSampler() -> GLuint
{
    constexpr float kAnisotropy = 8.0f;
    GLuint sampler = 0;
    glGenSamplers(1, &sampler);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glSamplerParameteri(sampler, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glSamplerParameteri(sampler, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glSamplerParameteri(sampler, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glSamplerParameterf(sampler, GL_TEXTURE_MAX_ANISOTROPY_EXT, kAnisotropy);
    return sampler;
}

} // namespace

auto MaterialGlsl() -> const char*
{
    return kMaterial;
}

MaterialUniforms::MaterialUniforms(GLuint program)
    : m_colour(glGetUniformLocation(program, "uColour"))
    , m_glow(glGetUniformLocation(program, "uGlow"))
    , m_unlit(glGetUniformLocation(program, "uUnlit"))
    , m_hasPicture(glGetUniformLocation(program, "uHasPicture"))
    , m_picture(glGetUniformLocation(program, "uPicture"))
    , m_tile(glGetUniformLocation(program, "uTile"))
    , m_offset(glGetUniformLocation(program, "uOffset"))
    , m_sampler(MakePictureSampler())
{
}

MaterialUniforms::~MaterialUniforms()
{
    glDeleteSamplers(1, &m_sampler);
}

void MaterialUniforms::Set(const Material& material, const PictureTextures& pictures) const
{
    const auto picture = pictures.find(material.picture);
    const GLuint texture = picture != pictures.end() ? picture->second : 0;

    glUniform3fv(m_colour, 1, material.colour.data());
    glUniform1f(m_glow, material.glow);
    glUniform1i(m_unlit, material.unlit ? 1 : 0);
    glUniform1i(m_hasPicture, texture != 0 ? 1 : 0);

    if (texture == 0)
        return;

    glUniform1i(m_picture, 0);
    glUniform2fv(m_tile, 1, material.tile.data());
    glUniform2fv(m_offset, 1, material.offset.data());
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, texture);
    glBindSampler(0, m_sampler);
}

void MaterialUniforms::ReleasePicture()
{
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindSampler(0, 0);
}

} // namespace gv::scene3d

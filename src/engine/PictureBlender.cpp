// The Blend node's shader (see PictureBlender.hpp), built from the list of modes in
// model/nodes/BlendNode.cpp.

#include "engine/PictureBlender.hpp"

#include "common/metrics/GlObjects.hpp"
#include "engine/FullScreenShader.hpp"
#include "model/nodes/BlendNode.hpp"

#include <string>

namespace gv::engine {

namespace {

// How the shader reads a picture (uReadsA, uReadsB).
constexpr GLint kReadsNothing = 0;
constexpr GLint kReadsOpaque = 1;
constexpr GLint kReadsSeeThrough = 2;

constexpr const char* kReadPictures = R"GLSL(#version 330 core
uniform sampler2D uA;
uniform sampler2D uB;
uniform int uReadsA;
uniform int uReadsB;
uniform int uMode;
uniform float uAmount;
in vec2 vUv;
out vec4 fragColor;

vec4 readPicture(sampler2D picture, int reads)
{
    if (reads == 0)
        return vec4(0.0);

    vec4 texel = clamp(texture(picture, vUv), 0.0, 1.0);
    return reads == 1 ? vec4(texel.rgb, 1.0) : texel;
}

)GLSL";

constexpr const char* kBlendPictures = R"GLSL(
// Both return colour times alpha, and alpha.
vec4 crossfade(vec4 a, vec4 b)
{
    return mix(vec4(a.rgb * a.a, a.a), vec4(b.rgb * b.a, b.a), uAmount);
}

vec4 layer(vec4 a, vec4 b)
{
    float covers = b.a * uAmount;
    vec3 top = mix(b.rgb, clamp(modeColour(a.rgb, b.rgb), 0.0, 1.0), a.a);
    return vec4(top * covers + a.rgb * a.a * (1.0 - covers), covers + a.a * (1.0 - covers));
}

void main()
{
    vec4 a = readPicture(uA, uReadsA);
    vec4 b = readPicture(uB, uReadsB);
    vec4 sum = uMode == 0 ? crossfade(a, b) : layer(a, b);
    fragColor = sum.a > 0.0 ? vec4(sum.rgb / sum.a, sum.a) : vec4(0.0);
}
)GLSL";

static_assert(static_cast<int>(model::BlendMode::Crossfade) == 0, "main() above");

/// GLSL's modeColour(a, b): each mode's line, picked by uMode.
auto ModeColourFunction() -> std::string
{
    std::string source = "vec3 modeColour(vec3 a, vec3 b)\n{\n";
    const auto modes = model::BlendModes();

    for (size_t i = 0; i < modes.size(); ++i)
    {
        if (modes[i].colour == nullptr)
            continue;

        source += "    if (uMode == " + std::to_string(i) + ")\n        return " + modes[i].colour +
                  ";\n";
    }

    return source + "    return b;\n}\n";
}

auto ReadsOf(const PictureBlender::Picture& picture) -> GLint
{
    if (picture.texture == 0)
        return kReadsNothing;

    return picture.alpha == PictureAlpha::Opaque ? kReadsOpaque : kReadsSeeThrough;
}

} // namespace

PictureBlender::PictureBlender()
{
    const std::string source = kReadPictures + ModeColourFunction() + kBlendPictures;
    m_program = LinkFullScreenShader(source.c_str());
    m_readsALocation = glGetUniformLocation(m_program, "uReadsA");
    m_readsBLocation = glGetUniformLocation(m_program, "uReadsB");
    m_modeLocation = glGetUniformLocation(m_program, "uMode");
    m_amountLocation = glGetUniformLocation(m_program, "uAmount");
    gl::GenVertexArrays(1, &m_vao);

    glUseProgram(m_program);
    glUniform1i(glGetUniformLocation(m_program, "uA"), 0); // the texture units Draw binds
    glUniform1i(glGetUniformLocation(m_program, "uB"), 1);
    glUseProgram(0);
}

PictureBlender::~PictureBlender()
{
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteProgram(m_program);
}

void PictureBlender::Draw(Picture a,
                          Picture b,
                          const model::BlendParams& settings,
                          GLuint fbo,
                          int width,
                          int height)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);

    glUseProgram(m_program);
    glUniform1i(m_readsALocation, ReadsOf(a));
    glUniform1i(m_readsBLocation, ReadsOf(b));
    glUniform1i(m_modeLocation, static_cast<GLint>(settings.mode));
    glUniform1f(m_amountLocation, settings.amount);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, b.texture);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, a.texture);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindVertexArray(0);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glUseProgram(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine

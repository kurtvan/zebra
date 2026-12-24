// The shader that mixes a fade's two pictures (see PictureMixer.hpp).

#include "engine/PictureMixer.hpp"

#include "common/metrics/GlObjects.hpp"
#include "engine/FullScreenShader.hpp"

namespace gv::engine {

namespace {

constexpr const char* kMixShader = R"GLSL(#version 330 core
uniform sampler2D uFrom;
uniform sampler2D uTo;
uniform float uAmount;
uniform bool uSeeThrough;
in vec2 vUv;
out vec4 fragColor;
void main()
{
    vec4 from = texture(uFrom, vUv);
    vec4 to = texture(uTo, vUv);
    vec4 mixed = mix(from, to, uAmount);

    if (uSeeThrough && mixed.a > 0.0)
        mixed.rgb = mix(from.rgb * from.a, to.rgb * to.a, uAmount) / mixed.a;

    fragColor = mixed;
}
)GLSL";

} // namespace

PictureMixer::PictureMixer()
    : m_program(LinkFullScreenShader(kMixShader))
    , m_amountLocation(glGetUniformLocation(m_program, "uAmount"))
    , m_seeThroughLocation(glGetUniformLocation(m_program, "uSeeThrough"))
{
    gl::GenVertexArrays(1, &m_vao);

    glUseProgram(m_program);
    glUniform1i(glGetUniformLocation(m_program, "uFrom"), 0); // the texture units Mix binds
    glUniform1i(glGetUniformLocation(m_program, "uTo"), 1);
    glUseProgram(0);
}

PictureMixer::~PictureMixer()
{
    gl::DeleteVertexArrays(1, &m_vao);
    gl::DeleteProgram(m_program);
}

void PictureMixer::Mix(GLuint from,
                       GLuint to,
                       float amount,
                       GLuint fbo,
                       int width,
                       int height,
                       bool seeThrough)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, width, height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_SCISSOR_TEST);

    glUseProgram(m_program);
    glUniform1f(m_amountLocation, amount);
    glUniform1i(m_seeThroughLocation, seeThrough ? 1 : 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, to);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, from);

    glBindVertexArray(m_vao);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glUseProgram(0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine

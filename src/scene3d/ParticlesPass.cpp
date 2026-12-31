// Drawing a Camera's glowing dots (ParticlesPass.hpp).

#include "scene3d/ParticlesPass.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticleGl.hpp"

#include <algorithm>
#include <cmath>

namespace gv::scene3d {

namespace {

constexpr const char* kLogCategory = "scene3d";

// One square facing the camera for each particle.
constexpr const char* kDotVertexShader = R"GLSL(#version 330 core
layout(location = 0) in vec4 aPositionAge;
layout(location = 1) in vec4 aVelocityLife;
uniform mat4 uToPicture;  // from the particles' own space, through their Transforms and the camera
uniform vec2 uFocal;      // the projection's scale, across and up
uniform float uHalfHeight; // of the picture, in pixels
uniform vec2 uSizes;      // across, at the start and end of a life
uniform vec3 uStartColour; // times the brightness, as is the end's
uniform vec3 uEndColour;
uniform vec2 uFades;      // the share of a life spent fading in, and out
uniform float uFog;       // the Camera's
out vec2 vAt;             // -1 to 1 across the dot
out vec3 vLight;

void main()
{
    float life = aVelocityLife.w;
    if (aPositionAge.w >= life)
    {
        gl_Position = vec4(0.0, 0.0, -2.0, 1.0); // dead: all four corners at one place out of sight
        vAt = vec2(0.0);
        vLight = vec3(0.0);
        return;
    }

    float lived = clamp(aPositionAge.w / life, 0.0, 1.0);
    float fadeIn = uFades.x > 0.0 ? smoothstep(0.0, uFades.x, lived) : 1.0;
    float fadeOut = uFades.y > 0.0 ? smoothstep(0.0, uFades.y, 1.0 - lived) : 1.0;
    vLight = mix(uStartColour, uEndColour, lived) * fadeIn * fadeOut;

    // A dot too small to cover a pixel would flicker as it moves: it's drawn a pixel in radius and
    // dimmer.
    vec4 centre = uToPicture * vec4(aPositionAge.xyz, 1.0);
    float radius = 0.5 * mix(uSizes.x, uSizes.y, lived);
    float pixel = max(centre.w, 0.0) / (uFocal.y * uHalfHeight);
    float drawn = max(radius, pixel);
    float shrunk = drawn > 0.0 ? radius / drawn : 0.0;
    vLight *= shrunk * shrunk;
    vLight *= exp(-uFog * length(vec3(centre.xy / uFocal, centre.w)));

    vAt = vec2(gl_VertexID & 1, gl_VertexID >> 1) * 2.0 - 1.0;
    gl_Position = centre + vec4(vAt * drawn * uFocal, 0.0, 0.0);
}
)GLSL";

constexpr const char* kDotFragmentShader = R"GLSL(#version 330 core
in vec2 vAt;
in vec3 vLight;
out vec4 fragColor;
void main()
{
    float soft = max(1.0 - dot(vAt, vAt), 0.0);
    fragColor = vec4(vLight * soft * soft, 0.0);
}
)GLSL";

constexpr const char* kAddVertexShader = R"GLSL(#version 330 core
void main()
{
    gl_Position = vec4(vec2((gl_VertexID << 1) & 2, gl_VertexID & 2) * 2.0 - 1.0, 0.0, 1.0);
}
)GLSL";

// Blended as light + picture * (1 - light), so a bright picture and bright dots reach white and
// never pass it.
constexpr const char* kAddFragmentShader = R"GLSL(#version 330 core
uniform sampler2D uGlow;
out vec4 fragColor;
void main()
{
    vec3 light = texelFetch(uGlow, ivec2(gl_FragCoord.xy), 0).rgb;
    fragColor = vec4(1.0 - exp(-light), 0.0);
}
)GLSL";

} // namespace

ParticlesPass::ParticlesPass()
{
    gl::GenVertexArrays(1, &m_dotArray);
    gl::GenVertexArrays(1, &m_emptyArray);

    // A square for each particle, not a corner.
    glBindVertexArray(m_dotArray);
    glVertexAttribDivisor(0, 1);
    glVertexAttribDivisor(1, 1);
    glBindVertexArray(0);
}

ParticlesPass::~ParticlesPass()
{
    gl::DeleteFramebuffers(1, &m_glowFbo);
    gl::DeleteTextures(1, &m_glow);
    gl::DeleteVertexArrays(1, &m_emptyArray);
    gl::DeleteVertexArrays(1, &m_dotArray);
    gl::DeleteProgram(m_add);
    gl::DeleteProgram(m_dots);
}

void ParticlesPass::LinkPrograms()
{
    if (m_linked)
        return;

    m_dots = LinkParticleProgram("dots", kDotVertexShader, kDotFragmentShader);
    m_add = LinkParticleProgram("add glow", kAddVertexShader, kAddFragmentShader);
    m_linked = true;

    m_toPicture = glGetUniformLocation(m_dots, "uToPicture");
    m_focal = glGetUniformLocation(m_dots, "uFocal");
    m_halfHeight = glGetUniformLocation(m_dots, "uHalfHeight");
    m_sizes = glGetUniformLocation(m_dots, "uSizes");
    m_startColour = glGetUniformLocation(m_dots, "uStartColour");
    m_endColour = glGetUniformLocation(m_dots, "uEndColour");
    m_fades = glGetUniformLocation(m_dots, "uFades");
    m_fog = glGetUniformLocation(m_dots, "uFog");
}

auto ParticlesPass::DotsOf(const DrawnObject& object) const -> std::optional<Dots>
{
    if (!object.particles)
        return std::nullopt;

    const auto copy = m_copies.find(object.nodeId);
    if (copy != m_copies.end())
    {
        SlotRuns all;
        all.Add({0, copy->second->count});
        return Dots{copy->second->buffer, all};
    }

    if (m_systems == nullptr)
        return std::nullopt;

    const auto system = m_systems->find(object.nodeId);
    if (system == m_systems->end())
        return std::nullopt;

    return Dots{system->second.Buffer(), system->second.Runs()};
}

void ParticlesPass::Draw(const PassFrame& frame)
{
    const auto& objects = frame.scene.objects;
    const bool seesParticles = std::ranges::any_of(
        objects, [this](const DrawnObject& object) { return DotsOf(object).has_value(); });

    if (!seesParticles)
        return;

    const bool firstTime = !m_linked;
    if (firstTime)
        LinkPrograms();

    PrepareGlow(frame);
    StartDrawingDots(frame);
    if (firstTime)
        RehearseDrawing();

    const Matrix viewProjection = Multiply(frame.projection, frame.view);
    for (const DrawnObject& object : objects)
    {
        const std::optional<Dots> dots = DotsOf(object);
        if (dots)
            DrawDots(object, *dots, viewProjection);
    }

    AddGlowTo(frame.framebuffer);

    glBlendFunc(GL_ONE, GL_ZERO);
    glDisable(GL_BLEND);
    glDepthMask(GL_TRUE);
    glBindVertexArray(0);
    glUseProgram(0);
}

void ParticlesPass::StartDrawingDots(const PassFrame& frame) const
{
    glUseProgram(m_dots);
    glUniform2f(m_focal, frame.projection[0], frame.projection[5]);
    glUniform1f(m_fog, frame.scene.camera.fog);
    glUniform1f(m_halfHeight, static_cast<float>(frame.height) * 0.5f);

    // Hidden by what's in front, but hiding nothing themselves.
    glDepthMask(GL_FALSE);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glBindVertexArray(m_dotArray);
}

void ParticlesPass::PrepareGlow(const PassFrame& frame)
{
    if (m_glowFbo == 0)
    {
        gl::GenFramebuffers(1, &m_glowFbo);
        gl::GenTextures(1, &m_glow);
    }

    glBindFramebuffer(GL_FRAMEBUFFER, m_glowFbo);
    const bool resized = frame.width != m_width || frame.height != m_height;

    if (resized)
    {
        m_width = frame.width;
        m_height = frame.height;
        glBindTexture(GL_TEXTURE_2D, m_glow);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, m_width, m_height, 0, GL_RGBA, GL_HALF_FLOAT,
                     nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
        glBindTexture(GL_TEXTURE_2D, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_glow, 0);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D,
                               frame.depthTexture, 0);

        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE)
            GV_LOG_ERROR(kLogCategory, "glow framebuffer %dx%d is incomplete", m_width, m_height);
    }

    glClearColor(0.0f, 0.0f, 0.0f, 0.0f);
    glClear(GL_COLOR_BUFFER_BIT);
}

void ParticlesPass::RehearseDrawing()
{
    const Particle dead{};
    GLuint buffer = 0;
    gl::GenBuffers(1, &buffer);
    glBindBuffer(GL_ARRAY_BUFFER, buffer);
    glBufferData(GL_ARRAY_BUFFER, kParticleBytes, &dead, GL_STATIC_DRAW);
    ReadParticlesFrom(buffer);
    glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, 1);
    gl::DeleteBuffers(1, &buffer);
}

void ParticlesPass::DrawDots(const DrawnObject& object,
                             const Dots& dots,
                             const Matrix& viewProjection) const
{
    const model::ParticlesParams& look = *object.particles;
    const float bright = look.brightness;
    const float scale = DotScale(object.transform);
    const Matrix toPicture = Multiply(viewProjection, object.transform);

    glUniformMatrix4fv(m_toPicture, 1, GL_FALSE, toPicture.data());
    glUniform2f(m_sizes, look.startSize * scale, look.endSize * scale);
    glUniform3f(m_startColour, look.startRed * bright, look.startGreen * bright,
                look.startBlue * bright);
    glUniform3f(m_endColour, look.endRed * bright, look.endGreen * bright, look.endBlue * bright);
    glUniform2f(m_fades, look.fadeIn, look.fadeOut);

    for (const SlotRun& run : dots.runs)
    {
        ReadParticlesFrom(dots.buffer, run.first);
        glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, run.count);
    }
}

void ParticlesPass::AddGlowTo(GLuint framebuffer) const
{
    glBindFramebuffer(GL_FRAMEBUFFER, framebuffer);
    glDisable(GL_DEPTH_TEST);
    glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_COLOR);
    glUseProgram(m_add);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, m_glow);
    glBindVertexArray(m_emptyArray);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glBindTexture(GL_TEXTURE_2D, 0);
    glEnable(GL_DEPTH_TEST);
}

} // namespace gv::scene3d

// Moving a Particles node's dots on the GPU (ParticleSystem.hpp).

#include "scene3d/ParticleSystem.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "field/FieldNoise.hpp"
#include "scene3d/ParticleGl.hpp"

#include <algorithm>
#include <cstddef>
#include <string>

namespace gv::scene3d {

namespace {

constexpr GLuint kElapsed = 2; //!< The attribute after a Particle's two.

// Each particle moves by its own seconds: the frame's, or for one that started within it, those
// since.
constexpr const char* kMoveShader = R"GLSL(
layout(location = 0) in vec4 aPositionAge;
layout(location = 1) in vec4 aVelocityLife;
layout(location = 2) in float aElapsed;
uniform vec3 uPush;           // gravity and wind
uniform float uDrag;
uniform float uTurbulence;
uniform float uTurbulenceSize;
uniform float uDrift;         // how far the swirls have moved on, in swirls
uniform float uSeed;
out vec4 oPositionAge;
out vec4 oVelocityLife;

// Swirling air: the cross product of two noises' slopes flows round without gathering particles
// anywhere.
vec3 swirlAt(vec3 position)
{
    vec3 at = position / uTurbulenceSize;
    vec3 a = gvFieldNoise(at + vec3(0.0, uDrift, 0.0), 1, 3, 1.0, uSeed).yzw;
    vec3 b = gvFieldNoise(at + vec3(uDrift, 0.0, 37.5), 1, 3, 1.0, uSeed + 10000.0).yzw;
    return 2.0 * cross(a, b);
}

void main()
{
    vec3 position = aPositionAge.xyz;
    vec3 velocity = aVelocityLife.xyz;
    float seconds = aElapsed;
    vec3 push = uPush;

    if (uTurbulence > 0.0)
        push += uTurbulence * swirlAt(position);

    // Exact for a steady push with drag, however long the step: the same path at any frame rate.
    // As the drag nears 0, `slowed` nears seconds and `moved` half their square.
    float dragged = uDrag * seconds;
    float slowed = dragged > 0.05 ? (1.0 - exp(-dragged)) / uDrag
                                  : seconds * (1.0 - dragged * (0.5 - dragged / 6.0));
    float moved = dragged > 0.05 ? (seconds - slowed) / uDrag
                                 : seconds * seconds * (0.5 - dragged * (1.0 - dragged * 0.25) / 6.0);

    oPositionAge = vec4(position + velocity * slowed + push * moved, aPositionAge.w + seconds);
    oVelocityLife = vec4(velocity * (1.0 - uDrag * slowed) + push * slowed, aVelocityLife.w);
}
)GLSL";

auto LinkMoveProgram() -> GLuint
{
    const std::string vertex =
        std::string("#version 330 core\n") + field::NoiseGlsl() + kMoveShader;
    const char* const kKept[] = {"oPositionAge", "oVelocityLife"};

    return LinkParticleProgram("move", vertex, "", kKept);
}

} // namespace

ParticleSystem::ParticleSystem()
    : m_program(LinkMoveProgram())
{
    FindUniforms();
    gl::GenBuffers(2, m_buffers.data());
    gl::GenVertexArrays(2, m_arrays.data());
    gl::GenBuffers(1, &m_startedBuffer);
    gl::GenVertexArrays(1, &m_startedArray);

    for (size_t i = 0; i < m_buffers.size(); ++i)
    {
        glBindVertexArray(m_arrays[i]);
        ReadParticlesFrom(m_buffers[i]);
    }

    glBindVertexArray(m_startedArray);
    ReadParticlesFrom(m_startedBuffer);
    glEnableVertexAttribArray(kElapsed);
    RehearseMoving();
    glBindVertexArray(0);
}

ParticleSystem::~ParticleSystem()
{
    gl::DeleteVertexArrays(1, &m_startedArray);
    gl::DeleteBuffers(1, &m_startedBuffer);
    gl::DeleteVertexArrays(2, m_arrays.data());
    gl::DeleteBuffers(2, m_buffers.data());
    gl::DeleteProgram(m_program);
}

void ParticleSystem::FindUniforms()
{
    m_push = glGetUniformLocation(m_program, "uPush");
    m_drag = glGetUniformLocation(m_program, "uDrag");
    m_turbulence = glGetUniformLocation(m_program, "uTurbulence");
    m_turbulenceSize = glGetUniformLocation(m_program, "uTurbulenceSize");
    m_driftLocation = glGetUniformLocation(m_program, "uDrift");
    m_seed = glGetUniformLocation(m_program, "uSeed");
}

void ParticleSystem::RehearseMoving()
{
    const Particle dead{};

    for (const GLuint buffer : m_buffers)
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, kParticleBytes, &dead, GL_DYNAMIC_COPY);
    }
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    glUseProgram(m_program);
    glBindVertexArray(m_arrays[m_current]);
    glEnable(GL_RASTERIZER_DISCARD);
    MoveInto(0, 0, 1);
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glUseProgram(0);
}

void ParticleSystem::Reset()
{
    m_ledger.Reset();
    m_lastFrame = -1;
    m_drift = 0.0;
}

auto ParticleSystem::Runs() const -> SlotRuns
{
    return SlotRunsOf(m_ledger.Oldest(), m_ledger.End(), m_capacity);
}

auto ParticleSystem::BirthsOf(const ParticleStream& stream) -> Births
{
    const bool emitsFromObjects = !stream.emitsFrom.empty();
    const bool someMayStart = stream.burst > 0 || stream.settings.flow > 0.0f;

    if (emitsFromObjects && someMayStart)
        m_surface.Follow(stream.emitsFrom);

    return {stream.burst, emitsFromObjects ? &m_surface : nullptr};
}

void ParticleSystem::Advance(const ParticleStream& stream, double seconds, long long frame)
{
    const bool movedThisFrame = frame >= 0 && frame == m_lastFrame;
    if (movedThisFrame)
        return;

    const model::ParticlesParams& settings = stream.settings;
    m_lastFrame = frame;
    m_drift += settings.turbulenceSpeed * std::max(seconds, 0.0);

    const std::uint64_t oldestBefore = m_ledger.Oldest();
    const std::uint64_t endBefore = m_ledger.End();
    m_ledger.Advance(settings, seconds, BirthsOf(stream));
    GrowBuffers(oldestBefore, endBefore);

    glUseProgram(m_program);
    SendForces(settings);
    glEnable(GL_RASTERIZER_DISCARD);
    MoveSurvivors(m_ledger.Oldest(), endBefore, static_cast<float>(std::max(seconds, 0.0)));
    MoveStarted();
    glDisable(GL_RASTERIZER_DISCARD);

    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glBindVertexArray(0);
    glUseProgram(0);
    m_current = 1 - m_current;
}

void ParticleSystem::GrowBuffers(std::uint64_t begin, std::uint64_t end)
{
    const int capacity = m_ledger.Capacity();
    if (capacity <= m_capacity)
        return;

    GLuint& to = m_buffers[1 - m_current];
    GLuint& from = m_buffers[m_current];
    const auto bytes = static_cast<GLsizeiptr>(capacity) * kParticleBytes;
    glBindBuffer(GL_COPY_WRITE_BUFFER, to);
    glBufferData(GL_COPY_WRITE_BUFFER, bytes, nullptr, GL_DYNAMIC_COPY);
    glBindBuffer(GL_COPY_READ_BUFFER, from);

    // A run without a wrap in the old ring has none in the new one, which is a multiple of its
    // size.
    std::uint64_t number = begin;
    for (const SlotRun& run : SlotRunsOf(begin, end, m_capacity))
    {
        const auto slot = static_cast<GLintptr>(number % static_cast<std::uint64_t>(capacity));
        glCopyBufferSubData(GL_COPY_READ_BUFFER, GL_COPY_WRITE_BUFFER,
                            static_cast<GLintptr>(run.first) * kParticleBytes,
                            slot * kParticleBytes,
                            static_cast<GLsizeiptr>(run.count) * kParticleBytes);
        number += static_cast<std::uint64_t>(run.count);
    }

    glBindBuffer(GL_COPY_WRITE_BUFFER, from);
    glBufferData(GL_COPY_WRITE_BUFFER, bytes, nullptr, GL_DYNAMIC_COPY);
    glBindBuffer(GL_COPY_READ_BUFFER, 0);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);
    m_current = 1 - m_current;
    m_capacity = capacity;
}

void ParticleSystem::SendForces(const model::ParticlesParams& settings) const
{
    glUniform3f(m_push, settings.windX, settings.windY - settings.gravity, settings.windZ);
    glUniform1f(m_drag, std::max(settings.drag, 0.0f));
    glUniform1f(m_turbulence, settings.turbulence);
    glUniform1f(m_turbulenceSize, std::max(settings.turbulenceSize, 0.001f));
    glUniform1f(m_driftLocation, static_cast<float>(m_drift));
    glUniform1f(m_seed, settings.seed);
}

void ParticleSystem::MoveSurvivors(std::uint64_t begin, std::uint64_t end, float seconds)
{
    glBindVertexArray(m_arrays[m_current]);
    glVertexAttrib1f(kElapsed, seconds); // the same for all: no array gives it

    for (const SlotRun& run : SlotRunsOf(begin, end, m_capacity))
        MoveInto(run.first, run.first, run.count);
}

void ParticleSystem::MoveStarted()
{
    const auto started = m_ledger.Started();
    const auto ago = m_ledger.StartedAgo();
    if (started.empty())
        return;

    const auto particleBytes = static_cast<GLsizeiptr>(started.size_bytes());
    const auto agoBytes = static_cast<GLsizeiptr>(ago.size_bytes());
    glBindVertexArray(m_startedArray);
    glBindBuffer(GL_ARRAY_BUFFER, m_startedBuffer);
    glBufferData(GL_ARRAY_BUFFER, particleBytes + agoBytes, nullptr, GL_STREAM_DRAW);
    glBufferSubData(GL_ARRAY_BUFFER, 0, particleBytes, started.data());
    glBufferSubData(GL_ARRAY_BUFFER, particleBytes, agoBytes, ago.data());
    glVertexAttribPointer(kElapsed, 1, GL_FLOAT, GL_FALSE, sizeof(float),
                          reinterpret_cast<const void*>(particleBytes));
    glBindBuffer(GL_ARRAY_BUFFER, 0);

    const std::uint64_t end = m_ledger.End();
    int first = 0;
    for (const SlotRun& run : SlotRunsOf(end - started.size(), end, m_capacity))
    {
        MoveInto(run.first, first, run.count);
        first += run.count;
    }
}

void ParticleSystem::MoveInto(int slot, int first, int count) const
{
    glBindBufferRange(GL_TRANSFORM_FEEDBACK_BUFFER, 0, m_buffers[1 - m_current],
                      static_cast<GLintptr>(slot) * kParticleBytes,
                      static_cast<GLsizeiptr>(count) * kParticleBytes);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArrays(GL_POINTS, first, count);
    glEndTransformFeedback();
}

} // namespace gv::scene3d

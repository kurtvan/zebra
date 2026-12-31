// Moving a Particles node's dots on the GPU (ParticleSystem.hpp).

#include "scene3d/ParticleSystem.hpp"

#include "common/metrics/GlObjects.hpp"
#include "field/FieldNoise.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticleGl.hpp"
#include "scene3d/ParticlePush.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>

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

#ifdef GV_PUSHED
    // Read halfway along the step, not where it starts: else dots going back and forth across a
    // valley, or round a swirl, would go a little wider each time.
    vec3 halfway = position + velocity * (0.5 * seconds);

    // Swirls carry dots rather than speed them up: sped up, they'd be flung out of the bends and
    // bunch between the swirls.
    if (uFieldSwirls)
        position += gvPushAt(halfway + gvPushAt(position) * (0.5 * seconds)) * seconds;
    else
        push += gvPushAt(halfway);
#endif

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

auto LinkMoveProgram(const std::string& pushGlsl) -> GLuint
{
    const std::string helpers =
        pushGlsl.empty() ? field::NoiseGlsl() : pushGlsl + "#define GV_PUSHED\n";
    const std::string vertex = "#version 330 core\n" + helpers + kMoveShader;
    const char* const kKept[] = {"oPositionAge", "oVelocityLife"};

    return LinkParticleProgram("move", vertex, "", kKept);
}

/// `matrix` without its move, as a mat3 uniform takes it.
auto TurnAndScaleOf(const Matrix& matrix) -> std::array<float, 9>
{
    return {matrix[0], matrix[1], matrix[2], matrix[4], matrix[5],
            matrix[6], matrix[8], matrix[9], matrix[10]};
}

} // namespace

ParticleMoveShader::ParticleMoveShader(const std::string& pushGlsl)
    : m_program(LinkMoveProgram(pushGlsl))
    , m_push(glGetUniformLocation(m_program, "uPush"))
    , m_drag(glGetUniformLocation(m_program, "uDrag"))
    , m_turbulence(glGetUniformLocation(m_program, "uTurbulence"))
    , m_turbulenceSize(glGetUniformLocation(m_program, "uTurbulenceSize"))
    , m_drift(glGetUniformLocation(m_program, "uDrift"))
    , m_seed(glGetUniformLocation(m_program, "uSeed"))
    , m_fieldPlace(glGetUniformLocation(m_program, "uFieldPlace"))
    , m_fieldBack(glGetUniformLocation(m_program, "uFieldBack"))
    , m_fieldAmount(glGetUniformLocation(m_program, "uFieldAmount"))
    , m_fieldSwirls(glGetUniformLocation(m_program, "uFieldSwirls"))
    , m_fieldSettings(glGetUniformLocation(m_program, kPushFieldUniforms))
{
    GLint linked = 0;
    glGetProgramiv(m_program, GL_LINK_STATUS, &linked);
    m_ok = linked != 0;
}

ParticleMoveShader::~ParticleMoveShader()
{
    gl::DeleteProgram(m_program);
}

void ParticleMoveShader::Use(const ParticleStream& stream, double drift) const
{
    glUseProgram(m_program);
    SendForces(stream.settings, drift);

    if (stream.push)
        SendPush(stream);
}

void ParticleMoveShader::SendPush(const ParticleStream& stream) const
{
    const ParticleField& push = *stream.push;
    const auto back = Inverse(push.place); // none: a Transform has flattened them to nothing
    const std::array<float, 9> turnBack = TurnAndScaleOf(back.value_or(kIdentity));

    glUniformMatrix4fv(m_fieldPlace, 1, GL_FALSE, push.place.data());
    glUniformMatrix3fv(m_fieldBack, 1, GL_FALSE, turnBack.data());
    glUniform1f(m_fieldAmount, back ? stream.settings.pushAmount : 0.0f);
    glUniform1i(m_fieldSwirls, stream.settings.pushMode == model::PushMode::Swirl ? 1 : 0);

    glUniform1fv(m_fieldSettings, static_cast<GLsizei>(push.uniforms.size()),
                 push.uniforms.data()); // may be none
}

auto ParticlePushShaderFor(ParticlePushShaders& shaders, const ParticleStream& stream)
    -> std::shared_ptr<ParticleMoveShader>
{
    if (!stream.push)
        return nullptr;

    const std::string glsl = PushGlsl(stream.push->program);
    auto& shader = shaders[glsl];

    if (shader == nullptr)
        shader = std::make_shared<ParticleMoveShader>(glsl);

    return shader;
}

ParticleSystem::ParticleSystem()
{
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
    MakeRoomForOne();
    RehearseMoving({});
}

ParticleSystem::~ParticleSystem()
{
    gl::DeleteVertexArrays(1, &m_startedArray);
    gl::DeleteBuffers(1, &m_startedBuffer);
    gl::DeleteVertexArrays(2, m_arrays.data());
    gl::DeleteBuffers(2, m_buffers.data());
}

void ParticleSystem::MakeRoomForOne()
{
    const Particle dead{};

    for (const GLuint buffer : m_buffers)
    {
        glBindBuffer(GL_ARRAY_BUFFER, buffer);
        glBufferData(GL_ARRAY_BUFFER, kParticleBytes, &dead, GL_DYNAMIC_COPY);
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
}

void ParticleSystem::PushWith(std::shared_ptr<const ParticleMoveShader> shader,
                              const ParticleStream& stream)
{
    const bool isNew = shader != m_pushedMove;
    m_pushedMove = std::move(shader);

    if (isNew && m_pushedMove != nullptr)
        RehearseMoving(stream);
}

auto ParticleSystem::MoveShaderFor(const ParticleStream& stream) const -> const ParticleMoveShader&
{
    const bool isPushed = stream.push && m_pushedMove != nullptr && m_pushedMove->Ok();
    return isPushed ? *m_pushedMove : m_plainMove;
}

void ParticleSystem::RehearseMoving(const ParticleStream& stream)
{
    // Into the buffer they're moved to next, where nothing is kept between frames.
    MoveShaderFor(stream).Use(stream, m_drift);
    glBindVertexArray(m_arrays[m_current]);
    glEnable(GL_RASTERIZER_DISCARD);
    MoveInto(m_buffers[1 - m_current], 0, 0, 1);
    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glBindVertexArray(0);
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

    return {.burst = stream.burst,
            .surface = emitsFromObjects ? &m_surface : nullptr,
            .where = stream.where ? &*stream.where : nullptr};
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

    MoveShaderFor(stream).Use(stream, m_drift);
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

void ParticleMoveShader::SendForces(const model::ParticlesParams& settings, double drift) const
{
    glUniform3f(m_push, settings.windX, settings.windY - settings.gravity, settings.windZ);
    glUniform1f(m_drag, std::max(settings.drag, 0.0f));
    glUniform1f(m_turbulence, settings.turbulence);
    glUniform1f(m_turbulenceSize, std::max(settings.turbulenceSize, 0.001f));
    glUniform1f(m_drift, static_cast<float>(drift));
    glUniform1f(m_seed, settings.seed);
}

void ParticleSystem::MoveSurvivors(std::uint64_t begin, std::uint64_t end, float seconds)
{
    glBindVertexArray(m_arrays[m_current]);
    glVertexAttrib1f(kElapsed, seconds); // the same for all: no array gives it

    for (const SlotRun& run : SlotRunsOf(begin, end, m_capacity))
        MoveInto(m_buffers[1 - m_current], run.first, run.first, run.count);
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
        MoveInto(m_buffers[1 - m_current], run.first, first, run.count);
        first += run.count;
    }
}

auto ParticleSystem::CopyDotsInto(GLuint buffer) const -> int
{
    int count = 0;
    for (const SlotRun& run : Runs())
        count += run.count;

    glBindBuffer(GL_COPY_WRITE_BUFFER, buffer);
    glBufferData(GL_COPY_WRITE_BUFFER, static_cast<GLsizeiptr>(count) * kParticleBytes, nullptr,
                 GL_DYNAMIC_COPY);
    glBindBuffer(GL_COPY_WRITE_BUFFER, 0);

    // Moved on by no time, with nothing pushing them, each comes out exactly as it is.
    const ParticleStream still{.settings = {.drag = 0.0f, .turbulence = 0.0f}};
    m_plainMove.Use(still, 0.0);
    glEnable(GL_RASTERIZER_DISCARD);
    glBindVertexArray(m_arrays[m_current]);
    glVertexAttrib1f(kElapsed, 0.0f);

    int slot = 0;
    for (const SlotRun& run : Runs())
    {
        MoveInto(buffer, slot, run.first, run.count);
        slot += run.count;
    }

    glDisable(GL_RASTERIZER_DISCARD);
    glBindBufferBase(GL_TRANSFORM_FEEDBACK_BUFFER, 0, 0);
    glBindVertexArray(0);
    glUseProgram(0);
    return count;
}

void ParticleSystem::MoveInto(GLuint buffer, int slot, int first, int count)
{
    glBindBufferRange(GL_TRANSFORM_FEEDBACK_BUFFER, 0, buffer,
                      static_cast<GLintptr>(slot) * kParticleBytes,
                      static_cast<GLsizeiptr>(count) * kParticleBytes);
    glBeginTransformFeedback(GL_POINTS);
    glDrawArrays(GL_POINTS, first, count);
    glEndTransformFeedback();
}

} // namespace gv::scene3d

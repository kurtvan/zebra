#pragma once

// One Particles node's dots on the GPU: moved once a frame by a vertex shader whose results are
// kept (transform feedback), and drawn by every Camera that sees them (ParticlesPass). Kept per
// loaded scene, by node id (engine::IsfNodeBuffers). GL 3.3 core, kept within what WebGL 2 has.
// Created, used and destroyed on one GL thread with its context current.

#include "scene3d/ParticleLedger.hpp"

#include <OpenGL/gl3.h>

#include <array>
#include <map>
#include <memory>
#include <string>

namespace gv::scene3d {

/// The vertex shader that moves particles by one step, with or without a field pushing them.
class ParticleMoveShader
{
public:
    /// `pushGlsl`: PushGlsl of the field that pushes them; empty for none, which costs nothing.
    explicit ParticleMoveShader(const std::string& pushGlsl = {});
    ~ParticleMoveShader();
    ParticleMoveShader(const ParticleMoveShader&) = delete;
    auto operator=(const ParticleMoveShader&) -> ParticleMoveShader& = delete;

    [[nodiscard]] auto Ok() const -> bool
    {
        return m_ok;
    }

    /// Moves what's drawn from now on as `stream` says, its turbulence having changed by `drift`
    /// swirls. A shader made for a field needs a stream with one.
    void Use(const ParticleStream& stream, double drift) const;

private:
    void SendForces(const model::ParticlesParams& settings, double drift) const;
    void SendPush(const ParticleStream& stream) const;

    GLuint m_program{0};
    bool m_ok{false}; //!< It linked.
    GLint m_push{-1}, m_drag{-1}, m_turbulence{-1}, m_turbulenceSize{-1}, m_drift{-1}, m_seed{-1};
    GLint m_fieldPlace{-1}, m_fieldBack{-1}, m_fieldAmount{-1}, m_fieldSwirls{-1},
        m_fieldSettings{-1};
};

/// A lane's compiled shaders for particles that a field pushes, by PushGlsl.
using ParticlePushShaders = std::map<std::string, std::shared_ptr<ParticleMoveShader>>;

/// The shader for the field that pushes `stream`, compiled into `shaders` if it's new; null when
/// none does.
auto ParticlePushShaderFor(ParticlePushShaders& shaders, const ParticleStream& stream)
    -> std::shared_ptr<ParticleMoveShader>;

class ParticleSystem
{
public:
    ParticleSystem();
    ~ParticleSystem();
    ParticleSystem(const ParticleSystem&) = delete;
    auto operator=(const ParticleSystem&) -> ParticleSystem& = delete;

    /// Moves them with `shader` from now on while a field pushes them (ParticlePushShaderFor
    /// `stream`): Advance never compiles. Null, or not Ok: no field does. They stay where they are.
    void PushWith(std::shared_ptr<const ParticleMoveShader> shader, const ParticleStream& stream);

    /// Moves on by `seconds` as `stream` says: starts new particles, moves the ones there are and
    /// lets go of the dead. Once per host `frame` (-1: every call is a frame), so two Cameras can
    /// share it.
    void Advance(const ParticleStream& stream, double seconds, long long frame);

    /// Back to none, as when its scene goes live.
    void Reset();

    [[nodiscard]] auto Alive() const -> int
    {
        return m_ledger.Alive();
    }

    /// Alive(), or kNoParticleCanStart when none are because Where lets none start.
    [[nodiscard]] auto AliveOrRefused() const -> int
    {
        const bool noneCanStart = m_ledger.Alive() == 0 && m_ledger.Refused();
        return noneCanStart ? kNoParticleCanStart : m_ledger.Alive();
    }

    /// The buffer of Particles, by slot; only those in Runs() hold particles, some of which may
    /// have died.
    [[nodiscard]] auto Buffer() const -> GLuint
    {
        return m_buffers[m_current];
    }
    [[nodiscard]] auto Runs() const -> SlotRuns;
    /// Copies the dots of Runs() into all of `buffer`, and returns how many. They stay as they are.
    /// It never waits for the GPU, as macOS's glCopyBufferSubData does.
    auto CopyDotsInto(GLuint buffer) const -> int;

private:
    /// What `stream` starts besides its flow, and where. Finds the surface's triangles only when
    /// something may start on it.
    auto BirthsOf(const ParticleStream& stream) -> Births;
    [[nodiscard]] auto MoveShaderFor(const ParticleStream& stream) const
        -> const ParticleMoveShader&;
    /// One dead particle in each buffer, for RehearseMoving.
    void MakeRoomForOne();
    /// Moves one particle with `stream`'s shader, changing none: the driver finishes a shader at
    /// its first use, which should be while its scene is prepared, not once it's live.
    void RehearseMoving(const ParticleStream& stream);
    /// Makes room for the ledger's capacity, keeping particles `begin` up to `end`.
    void GrowBuffers(std::uint64_t begin, std::uint64_t end);
    void MoveSurvivors(std::uint64_t begin, std::uint64_t end, float seconds);
    void MoveStarted();
    /// Moves `count` particles from `first` in the bound vertex array into slots of `buffer`, from
    /// `slot` on.
    static void MoveInto(GLuint buffer, int slot, int first, int count);

    ParticleLedger m_ledger;
    EmitSurface m_surface; //!< The objects its stream last started particles on.
    std::array<GLuint, 2>
        m_buffers{}; //!< Where they are, and where they're moved to: they swap each frame.
    std::array<GLuint, 2> m_arrays{}; //!< Reading each of those.
    GLuint m_startedBuffer{0};        //!< This frame's new ones, then how long ago each started.
    GLuint m_startedArray{0};
    int m_current{0};
    int m_capacity{0}; //!< Slots in each buffer.
    long long m_lastFrame{-1};
    double m_drift{0.0}; //!< How far the turbulence has changed, in swirls.

    ParticleMoveShader m_plainMove;                         //!< With no field pushing them.
    std::shared_ptr<const ParticleMoveShader> m_pushedMove; //!< With one; null: none does.
};

} // namespace gv::scene3d

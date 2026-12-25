#pragma once

// One Particles node's dots on the GPU: moved once a frame by a vertex shader whose results are
// kept (transform feedback), and drawn by every Camera that sees them (ParticlesPass). Kept per
// loaded scene, by node id (engine::IsfNodeBuffers). GL 3.3 core, kept within what WebGL 2 has.
// Created, used and destroyed on one GL thread with its context current.

#include "scene3d/ParticleLedger.hpp"

#include <OpenGL/gl3.h>

#include <array>

namespace gv::scene3d {

class ParticleSystem
{
public:
    ParticleSystem();
    ~ParticleSystem();
    ParticleSystem(const ParticleSystem&) = delete;
    auto operator=(const ParticleSystem&) -> ParticleSystem& = delete;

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

    /// The buffer of Particles, by slot; only those in Runs() hold particles, some of which may
    /// have died.
    [[nodiscard]] auto Buffer() const -> GLuint
    {
        return m_buffers[m_current];
    }
    [[nodiscard]] auto Runs() const -> SlotRuns;

private:
    void FindUniforms();
    /// What `stream` starts besides its flow, and where. Finds the surface's triangles only when
    /// something may start on it.
    auto BirthsOf(const ParticleStream& stream) -> Births;
    /// Moves one dead particle: the driver finishes the shader at its first use, which should be
    /// while its scene is prepared, not once it's live.
    void RehearseMoving();
    /// Makes room for the ledger's capacity, keeping particles `begin` up to `end`.
    void GrowBuffers(std::uint64_t begin, std::uint64_t end);
    void SendForces(const model::ParticlesParams& settings) const;
    void MoveSurvivors(std::uint64_t begin, std::uint64_t end, float seconds);
    void MoveStarted();
    /// Moves `count` particles from `first` in the bound vertex array into slots from `slot` on.
    void MoveInto(int slot, int first, int count) const;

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

    GLuint m_program{0};
    GLint m_push{-1}, m_drag{-1}, m_turbulence{-1}, m_turbulenceSize{-1}, m_driftLocation{-1},
        m_seed{-1};
};

} // namespace gv::scene3d

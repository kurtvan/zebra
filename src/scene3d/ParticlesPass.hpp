#pragma once

// Draws the Particles nodes a Camera sees as soft glowing dots: hidden by the solid objects drawn
// before them, their light added up and brought gently towards white. ParticleSystem moves them.

#include "scene3d/CameraRenderer.hpp"
#include "scene3d/CopiedDots.hpp"
#include "scene3d/ParticleSystem.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <optional>
#include <string>
#include <utility>

namespace gv::scene3d {

/// A scene's Particles nodes' dots, by node id.
using ParticleSystems = std::map<std::string, ParticleSystem>;

/// The dots gather in a picture of their own, in half floats, so any number of them add up without
/// clipping or banding; then `1 - e^-light` of it goes over the Camera's picture.
class ParticlesPass : public Pass
{
public:
    ParticlesPass();
    ~ParticlesPass() override;
    ParticlesPass(const ParticlesPass&) = delete;
    auto operator=(const ParticlesPass&) -> ParticlesPass& = delete;

    /// Draws from `systems`, already moved this frame, until told otherwise. Null: none.
    void DrawFrom(const ParticleSystems* systems)
    {
        m_systems = systems;
    }
    /// Draws these copies of a live show's dots from now on, rather than a system's.
    void ShowCopies(DotsByNode copies)
    {
        m_copies = std::move(copies);
    }

    /// Links its programs, unless it has. Only a Camera that sees particles needs them: Draw does
    /// this too, but it's slow.
    void LinkPrograms();
    void Draw(const PassFrame& frame) override;

private:
    /// Where a node's dots are: in `buffer`, by slot, those of `runs`.
    struct Dots {
        GLuint buffer{0};
        SlotRuns runs;
    };

    /// Nullopt: `object` isn't particles, or there are none of its to draw.
    [[nodiscard]] auto DotsOf(const DrawnObject& object) const -> std::optional<Dots>;
    /// Its own picture at the Camera's size, with the Camera's depth.
    void PrepareGlow(const PassFrame& frame);
    /// Sets the program that draws them, and the blending.
    void StartDrawingDots(const PassFrame& frame) const;
    /// Draws one dead particle: the driver finishes the shader at its first draw, which should be
    /// while its scene is prepared, not once it's live.
    static void RehearseDrawing();
    /// `dots`, looking as `object` says and where its Transforms put them.
    void DrawDots(const DrawnObject& object, const Dots& dots, const Matrix& viewProjection) const;
    void AddGlowTo(GLuint framebuffer) const;

    const ParticleSystems* m_systems{nullptr};
    DotsByNode m_copies;
    GLuint m_dots{0}; //!< The program that draws them.
    GLuint m_add{0};  //!< The one that adds their light to the Camera's picture.
    GLuint m_dotArray{0}, m_emptyArray{0};
    GLuint m_glowFbo{0}, m_glow{0};
    int m_width{0}, m_height{0};
    bool m_linked{false};
    GLint m_toPicture{-1}, m_focal{-1}, m_halfHeight{-1}, m_sizes{-1}, m_startColour{-1},
        m_endColour{-1}, m_fades{-1}, m_fog{-1};
};

} // namespace gv::scene3d

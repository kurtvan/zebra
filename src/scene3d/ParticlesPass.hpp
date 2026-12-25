#pragma once

// Draws the Particles nodes a Camera sees as soft glowing dots: hidden by the solid objects drawn
// before them, their light added up and brought gently towards white. ParticleSystem moves them.

#include "scene3d/CameraRenderer.hpp"
#include "scene3d/ParticleSystem.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <string>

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

    void Draw(const PassFrame& frame) override;

private:
    /// Links its programs. Only a Camera that sees particles needs them.
    void LinkPrograms();
    [[nodiscard]] auto SystemOf(const DrawnObject& object) const -> const ParticleSystem*;
    /// Its own picture at the Camera's size, with the Camera's depth.
    void PrepareGlow(const PassFrame& frame);
    /// Draws one dead particle: the driver finishes the shader at its first draw, which should be
    /// while its scene is prepared, not once it's live.
    static void RehearseDrawing();
    /// `system`'s dots, looking as `object` says and where its Transforms put them.
    void DrawDots(const DrawnObject& object,
                  const ParticleSystem& system,
                  const Matrix& viewProjection) const;
    void AddGlowTo(GLuint framebuffer) const;

    const ParticleSystems* m_systems{nullptr};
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

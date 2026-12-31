#pragma once

// Draws what a Camera sees (a Scene) into a picture, in passes. GL 3.3 core, kept within what WebGL 2 has (no
// line mode, no geometry shaders). Created, used and destroyed on one GL thread with its context current.

#include "scene3d/Aim.hpp"
#include "scene3d/CopiedDots.hpp"
#include "scene3d/Flight.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/Lighting.hpp"
#include "scene3d/MaterialUniforms.hpp"
#include "scene3d/Meshes.hpp"

#include <OpenGL/gl3.h>

#include <map>
#include <memory>
#include <string>
#include <utility>
#include <vector>

namespace gv::scene3d {

/// One frame of one Camera, as each of its passes sees it. The passes draw in order into the Camera's
/// framebuffer, its colour and depth, so a later one sees what the ones before drew and where.
struct PassFrame
{
    const Scene& scene;
    WorldPoint eye;        //!< Where the camera is this frame (after flying).
    Matrix view;           //!< World to camera (ViewMatrix).
    Matrix projection;     //!< Camera to clip (ProjectionMatrix).
    int width{0}, height{0}; //!< The Camera's own resolution.
    GLuint framebuffer{0}; //!< The Camera's own, bound: a pass that unbinds it binds it again.
    GLuint depthTexture{0}; //!< What the passes before wrote: a pass that reads it samples a copy.
    const PictureTextures& pictures; //!< What Materials show.
};

/// A way of drawing a Scene's objects: as triangles, or by marching rays (FieldSurfacesPass).
class Pass
{
public:
    virtual ~Pass() = default;
    virtual void Draw(const PassFrame& frame) = 0;
};

/// Each drawn object's mesh, lit by sun and point lights: diffuse plus ambient, with depth.
class TrianglesPass : public Pass
{
public:
    TrianglesPass();
    ~TrianglesPass() override;
    TrianglesPass(const TrianglesPass&) = delete;
    auto operator=(const TrianglesPass&) -> TrianglesPass& = delete;

    void Draw(const PassFrame& frame) override;

    /// How many meshes it has sent to the GPU so far: one per object, again only when its detail changes.
    auto MeshUploads() const -> int
    {
        return m_uploads;
    }

private:
    struct CachedMesh
    {
        model::NodeType kind{model::NodeType::Box};
        int detail{0}; //!< MeshDetail it was built from.
        GLuint vao{0}, vbo{0};
        int count{0};
    };
    /// `object`'s mesh, built or rebuilt if its detail changed.
    auto MeshFor(const DrawnObject& object) -> const CachedMesh&;
    /// Frees the meshes of objects `scene` no longer has.
    void DropUnseenMeshes(const Scene& scene);
    /// Draws `object` with the program in use, whose camera and lights are set.
    void DrawObject(const DrawnObject& object, const PictureTextures& pictures);

    GLuint m_program{0};
    GLint m_model{-1}, m_scale{-1}, m_thickness{-1}, m_viewProjection{-1};
    LightUniforms m_lights;
    MaterialUniforms m_material;
    std::map<std::string, CachedMesh> m_meshes; //!< By object node id.
    int m_uploads{0};
};

class FieldSurfacesPass;
class FieldSurfacesShader;
class ParticlesPass;
class ParticleSystem;

/// One Camera node's drawing: its passes, its own colour and depth at its resolution, and where it has flown to.
class CameraRenderer
{
public:
    CameraRenderer();
    ~CameraRenderer();

    /// Draws `scene` at width x height divided by `divisor` and scales it into all of `fbo` (width x height),
    /// opaque. Flies `timeDelta` seconds further first, once per host `frame` (-1: every draw is a frame), as an
    /// ISF shader's TIME moves. Leaves framebuffer 0 bound, depth testing and culling off.
    void Draw(const Scene& scene, float timeDelta, long long frame, GLuint fbo, int width, int height, int divisor = 1);

    /// Finds its field objects with `shader` from now on (FieldSurfacesShaderFor its scene): Draw never
    /// compiles, so a new set of them needs its shader first. Null: it has none.
    void UseFieldShader(std::shared_ptr<FieldSurfacesShader> shader);

    /// Draws its Particles from `systems`, by node id, moved this frame already. Null: none.
    void DrawParticlesFrom(const std::map<std::string, ParticleSystem>* systems);
    /// Draws its Particles from these copies of a live show's dots from now on.
    void ShowCopiedDots(DotsByNode copies);
    /// Gets ready to draw particles, which is slow the first time.
    void PrepareForParticles();
    /// The pictures its objects' Materials show from now on, drawn already.
    void ShowPictures(PictureTextures pictures);

    /// Back to where it starts, as when its scene goes live.
    void Reset();

    /// How far it has got from where it started.
    auto Flown() const -> WorldPoint
    {
        return m_flight.Offset();
    }
    auto Triangles() const -> const TrianglesPass&
    {
        return *m_triangles;
    }

private:
    void Resize(int width, int height);
    /// Flies this frame's bit of the way, unless this host `frame` has flown already. Returns the
    /// seconds it moved on by: 0 if it had.
    auto FlyOnce(const CameraView& camera, float timeDelta, long long frame) -> float;
    /// `camera` as it's seated this frame: facing and placed on what it rides, if anything.
    auto SeatCamera(const CameraView& camera) const -> std::pair<CameraView, WorldPoint>;
    /// `camera` as it faces from `eye` this frame: turned towards its Look at, if it has one.
    auto AimView(const CameraView& camera, const WorldPoint& eye, float seconds) -> CameraView;
    /// Clears the Camera's framebuffer to its background and runs every pass into it.
    void DrawPasses(const PassFrame& frame);

    std::vector<std::unique_ptr<Pass>> m_passes; //!< In order: the triangles first.
    TrianglesPass* m_triangles{nullptr};
    FieldSurfacesPass* m_fields{nullptr};
    ParticlesPass* m_particles{nullptr};      //!< Last: solid objects hide the dots behind them.
    GLuint m_fbo{0}, m_colour{0}, m_depth{0}; //!< At the Camera's resolution.
    int m_width{0}, m_height{0};
    Flight m_flight;
    AimMemory m_aim; //!< Where Look at last turned it.
    bool m_wasRiding{false};
    PictureTextures m_pictures;
    long long m_lastFrame{-1};
};

} // namespace gv::scene3d

#pragma once

// A Raymarch node's landscape: where its camera is, which way each pixel's ray looks and where the sun is (pure
// maths, so tests follow the same rays on the CPU), and the fragment shader that lights and colours the ground
// each ray meets. The marching is shared with the Camera (scene3d/FieldSurfaces). FieldShader
// (engine/FieldPicture) links it.

#include "engine/RenderPlan.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/SurfaceUniforms.hpp"

#include <OpenGL/gl3.h>

#include <string>

namespace gv::engine {

using scene3d::Vec3;

/// A Raymarch camera this frame, and its sun.
struct TerrainView
{
    scene3d::WorldPoint eye{}; //!< Where the camera is.
    scene3d::CameraRays rays{};
    Vec3 toSun{}; //!< Towards the sun, unit length.
};

/// The view of `terrain`'s camera once it has `flown` (scene3d::Flight::Offset) from where it starts, for a
/// picture `aspect` wide per unit high.
auto TerrainViewOf(const model::RaymarchParams& terrain,
                   const scene3d::WorldPoint& flown,
                   float aspect) -> TerrainView;

/// What comes before the terrain fragment shader's main: the shared march to the ground `program`'s field makes
/// (scene3d/FieldSurfaces). GLSL ES 3.00 after its #version and precision lines; the text never depends on a
/// setting's number.
auto TerrainGlsl(const field::FieldProgram& program) -> std::string;

/// The terrain fragment shader's uniforms and main, after TerrainGlsl.
auto TerrainMainGlsl() -> const char*;

/// A linked terrain shader's uniforms.
class TerrainUniforms
{
public:
    explicit TerrainUniforms(GLuint program);

    /// Sets `step`'s camera (which has `flown` that far), sun, sky, colours and quality on the program, which is
    /// in use, for a picture `width` x `height`.
    void Set(const FieldStep& step, int width, int height, const scene3d::WorldPoint& flown) const;

private:
    scene3d::RayUniforms m_rays;
    scene3d::SurfaceUniforms m_ground;
    GLint m_maxSteps{-1}, m_maxDistance{-1};
    GLint m_toSun{-1}, m_sun{-1}, m_sky{-1}, m_fog{-1};
};

} // namespace gv::engine

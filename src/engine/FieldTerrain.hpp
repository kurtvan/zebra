#pragma once

// A Raymarch node's landscape: where its camera is, which way each pixel's ray looks and where the sun is (pure
// maths, so tests follow the same rays on the CPU), and the fragment shader that marches each ray to the ground
// its field makes and lights it. FieldShader (engine/FieldPicture) links the shader after the field's function.

#include "engine/RenderPlan.hpp"

#include <OpenGL/gl3.h>

#include <array>

namespace gv::engine {

using Vec3 = std::array<float, 3>;

/// A Raymarch camera this frame, and its sun.
struct TerrainView
{
    Vec3 eye{};     //!< Where the camera is.
    Vec3 forward{}; //!< The way it looks, unit length.
    Vec3 right{};   //!< Level, square to forward, unit length.
    Vec3 up{};      //!< Square to both, unit length.
    /// How far the picture's right and top edges are off centre, per unit forward.
    std::array<float, 2> lens{};
    Vec3 toSun{}; //!< Towards the sun, unit length.
};

/// The view of `terrain`'s camera after flying `travelled` units level the way it's turned, for a picture
/// `aspect` wide per unit high.
auto TerrainViewOf(const model::RaymarchParams& terrain, float travelled, float aspect) -> TerrainView;

/// The way the ray through picture point (u, v) looks, 0..1 each from the bottom left, unit length: as the
/// shader works it out.
auto RayThrough(const TerrainView& view, float u, float v) -> Vec3;

/// The steepest the ground can be (rise over run), from its field's bound times `heightScale`. The shader steps
/// no more carefully than this needs. Negative: the field has no bound.
auto SteepestSlope(const field::DistanceBound& bound, float heightScale) -> float;

/// The terrain fragment shader's uniforms and main, after the field function `gvField` (GLSL ES 3.00 but for
/// its first line). The field is read on the ground: its x and y are world x and z, its number the height.
auto TerrainMainGlsl() -> const char*;

/// Sets `step`'s camera (flown `travelled` along), sun, sky, colours and quality on `program`, a linked terrain
/// shader in use, for a picture `width` x `height`.
void SetTerrainUniforms(GLuint program, const FieldStep& step, int width, int height, float travelled);

} // namespace gv::engine

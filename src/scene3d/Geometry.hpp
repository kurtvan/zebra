#pragma once

// The maths of drawing a Scene as triangles: each object's mesh and where the camera looks from. Pure (no GL),
// so tests check it.

#include "scene3d/Scene3d.hpp"

#include <array>
#include <optional>
#include <vector>

namespace gv::scene3d {

constexpr int kVertexFloats = 8; //!< A mesh vertex: position (3), normal (3), UV (2).

/// What decides `object`'s mesh: its shape settings (a Box's size), not where it is or how it looks. A mesh
/// is rebuilt only when this changes.
auto ShapeKey(const DrawnObject& object) -> std::vector<float>;

/// `object` as triangles in its own space, kVertexFloats per vertex, three vertices each, counter-clockwise seen
/// from outside; empty for a kind with no mesh.
auto MeshOf(const DrawnObject& object) -> std::vector<float>;

/// The way the camera looks, unit length (as SceneLight::direction is for a sun).
auto Forward(const CameraView& camera) -> Vec3;

/// Where the camera is after flying `distance` forward from where it starts.
auto EyeOf(const CameraView& camera, float distance) -> Vec3;

/// From the world to the camera's space, as GL's: looking along -z, y up.
auto ViewMatrix(const CameraView& camera, Vec3 eye) -> Matrix;

/// The camera's perspective, for a picture `aspect` wide per unit high.
auto ProjectionMatrix(const CameraView& camera, float aspect) -> Matrix;

/// a * b: b applied first.
auto Multiply(const Matrix& a, const Matrix& b) -> Matrix;

/// The transform that undoes `transform` (moves, turns and scales); nullopt if it flattens things.
auto Inverse(const Matrix& transform) -> std::optional<Matrix>;

/// `direction`, or the way between two points, turned and scaled by `transform` but not moved.
auto DirectionThrough(const Matrix& transform, Vec3 direction) -> Vec3;

/// The rays through each point of a camera's picture, for finding what it sees without triangles. They're
/// taken from the triangles' own matrices, so both ways of drawing agree on where everything is.
struct CameraRays {
    Vec3 forward{}; //!< The way it looks, unit length.
    Vec3 right{};   //!< Square to forward, unit length.
    Vec3 up{};      //!< Square to both, unit length.
    /// How far the picture's right and top edges are off centre, per unit forward.
    std::array<float, 2> lens{};
};
auto RaysOf(const Matrix& view, const Matrix& projection) -> CameraRays;

/// The way the ray through picture point (u, v) looks, 0..1 each from the bottom left, unit length: as the
/// shaders work it out.
auto RayThrough(const CameraRays& rays, float u, float v) -> Vec3;

} // namespace gv::scene3d

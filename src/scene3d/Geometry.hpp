#pragma once

// The maths of drawing a Scene from where its camera looks: its view, its perspective and transforms. Pure
// (no GL), so tests check it. The objects' triangles are in Meshes.hpp.

#include "scene3d/Scene3d.hpp"

#include <array>
#include <optional>

namespace gv::scene3d {

/// The way the camera looks, unit length (as SceneLight::direction is for a sun).
auto Forward(const CameraView& camera) -> Vec3;

/// Where the camera is once it has `flown` (Flight::Offset) from where it starts.
auto EyeOf(const CameraView& camera, const WorldPoint& flown) -> WorldPoint;

/// `point` as floats, as shaders take it.
auto Rounded(const WorldPoint& point) -> Vec3;

/// From the world to the camera's space, as GL's: looking along -z, y up.
auto ViewMatrix(const CameraView& camera, Vec3 eye) -> Matrix;

/// The camera's perspective, for a picture `aspect` wide per unit high.
auto ProjectionMatrix(const CameraView& camera, float aspect) -> Matrix;

/// a * b: b applied first.
auto Multiply(const Matrix& a, const Matrix& b) -> Matrix;

/// The transform that undoes `transform` (moves, turns and scales); nullopt if it flattens things.
auto Inverse(const Matrix& transform) -> std::optional<Matrix>;

/// `direction`, or the way between two points, turned and scaled by `transform` but not moved.
auto DirectionThrough(const Matrix& transform, const WorldPoint& direction) -> WorldPoint;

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

/// What a Transform does: scales, then rotates about X, then Y, then Z (counter-clockwise seen from the
/// axis's positive end), then moves.
auto TransformMatrix(const model::TransformParams& params) -> Matrix;

/// `point` moved by `matrix`.
auto MovePoint(const Matrix& matrix, Vec3 point) -> Vec3;

/// `direction` turned by `matrix` (its moves left out), unit length.
auto TurnDirection(const Matrix& matrix, Vec3 direction) -> Vec3;

/// How many times bigger `transform` makes a particle's dot. A dot has no sides to stretch, so
/// scales that differ are averaged.
auto DotScale(const Matrix& transform) -> float;

} // namespace gv::scene3d

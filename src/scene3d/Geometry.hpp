#pragma once

// The maths of drawing a Scene from where its camera looks: its view, its perspective and transforms. Pure
// (no GL), so tests check it. The objects' triangles are in Meshes.hpp.

#include "scene3d/Scene3d.hpp"

namespace gv::scene3d {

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

/// What a Transform does: scales, then rotates about X, then Y, then Z (counter-clockwise seen from the
/// axis's positive end), then moves.
auto TransformMatrix(const model::TransformParams& params) -> Matrix;

/// `point` moved by `matrix`.
auto MovePoint(const Matrix& matrix, Vec3 point) -> Vec3;

/// `direction` turned by `matrix` (its moves left out), unit length.
auto TurnDirection(const Matrix& matrix, Vec3 direction) -> Vec3;

} // namespace gv::scene3d

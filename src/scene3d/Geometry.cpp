#include "scene3d/Geometry.hpp"

#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

auto Radians(float degrees) -> float
{
    return degrees * std::numbers::pi_v<float> / 180.0f;
}

auto Dot(Vec3 a, Vec3 b) -> float
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

auto Cross(Vec3 a, Vec3 b) -> Vec3
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

/// Turns `right` and `up` about the way the view faces, by `degrees`.
void RollBy(float degrees, Vec3& right, Vec3& up)
{
    const float cosine = std::cos(Radians(degrees));
    const float sine = std::sin(Radians(degrees));
    const Vec3 levelRight = right;
    const Vec3 levelUp = up;

    for (size_t axis = 0; axis < 3; ++axis)
    {
        right[axis] = levelRight[axis] * cosine + levelUp[axis] * sine;
        up[axis] = levelUp[axis] * cosine - levelRight[axis] * sine;
    }
}

} // namespace

auto Forward(const CameraView& camera) -> Vec3
{
    const float turn = Radians(camera.turn);
    const float tilt = Radians(camera.tilt);
    return {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
}

auto EyeOf(const CameraView& camera, const WorldPoint& flown) -> WorldPoint
{
    WorldPoint eye{};
    for (size_t axis = 0; axis < 3; ++axis)
        eye[axis] = camera.position[axis] + flown[axis];

    return eye;
}

auto Rounded(const WorldPoint& point) -> Vec3
{
    return {static_cast<float>(point[0]), static_cast<float>(point[1]),
            static_cast<float>(point[2])};
}

auto ViewMatrix(const CameraView& camera, Vec3 eye) -> Matrix
{
    // Unrolled, right is level; up is square to it and to forward.
    const float turn = Radians(camera.turn);
    const float tilt = Radians(camera.tilt);
    const Vec3 forward = Forward(camera);
    Vec3 right{std::cos(turn), 0.0f, std::sin(turn)};
    Vec3 up{-std::sin(turn) * std::sin(tilt), std::cos(tilt), std::cos(turn) * std::sin(tilt)};

    if (camera.roll != 0.0f)
        RollBy(camera.roll, right, up);

    return {right[0],         up[0],         -forward[0],       0.0f,  right[1],    up[1],
            -forward[1],      0.0f,          right[2],          up[2], -forward[2], 0.0f,
            -Dot(right, eye), -Dot(up, eye), Dot(forward, eye), 1.0f};
}

auto ProjectionMatrix(const CameraView& camera, float aspect) -> Matrix
{
    constexpr float kNear = 0.05f;
    constexpr float kFar = 2000.0f;
    const float focal = 1.0f / std::tan(Radians(camera.fieldOfView) * 0.5f);
    Matrix m{};
    m[0] = focal / aspect;
    m[5] = focal;
    m[10] = (kFar + kNear) / (kNear - kFar);
    m[11] = -1.0f;
    m[14] = 2.0f * kFar * kNear / (kNear - kFar);
    return m;
}

auto Multiply(const Matrix& a, const Matrix& b) -> Matrix
{
    Matrix m{};
    for (int column = 0; column < 4; ++column)
        for (int row = 0; row < 4; ++row)
            for (int k = 0; k < 4; ++k)
                m[static_cast<size_t>(column * 4 + row)] += a[static_cast<size_t>(k * 4 + row)] * b[static_cast<size_t>(column * 4 + k)];
    return m;
}

auto Inverse(const Matrix& transform) -> std::optional<Matrix>
{
    const Vec3 x{transform[0], transform[1], transform[2]};
    const Vec3 y{transform[4], transform[5], transform[6]};
    const Vec3 z{transform[8], transform[9], transform[10]};

    const float volume = Dot(x, Cross(y, z));
    if (!std::isnormal(volume))
        return std::nullopt;

    // The rows of the inverse are the columns' cross products over the volume.
    const std::array<Vec3, 3> rows{Cross(y, z), Cross(z, x), Cross(x, y)};
    const Vec3 moved{transform[12], transform[13], transform[14]};
    Matrix inverse = kIdentity;
    for (size_t row = 0; row < 3; ++row)
    {
        for (size_t column = 0; column < 3; ++column)
            inverse[column * 4 + row] = rows[row][column] / volume;
        inverse[12 + row] = -Dot(rows[row], moved) / volume;
    }
    return inverse;
}

auto DirectionThrough(const Matrix& transform, const WorldPoint& direction) -> WorldPoint
{
    WorldPoint put{};
    for (size_t row = 0; row < 3; ++row)
        put[row] = transform[row] * direction[0] + transform[4 + row] * direction[1] +
                   transform[8 + row] * direction[2];
    return put;
}

auto RaysOf(const Matrix& view, const Matrix& projection) -> CameraRays
{
    // The view's rows are the camera's right, up and backward directions in the world.
    return {.forward = {-view[2], -view[6], -view[10]},
            .right = {view[0], view[4], view[8]},
            .up = {view[1], view[5], view[9]},
            .lens = {1.0f / projection[0], 1.0f / projection[5]}};
}

auto RayThrough(const CameraRays& rays, float u, float v) -> Vec3
{
    const float across = (u * 2.0f - 1.0f) * rays.lens[0];
    const float upward = (v * 2.0f - 1.0f) * rays.lens[1];

    Vec3 ray{};
    for (size_t i = 0; i < 3; ++i)
        ray[i] = rays.forward[i] + across * rays.right[i] + upward * rays.up[i];

    const float length = std::sqrt(Dot(ray, ray));
    for (float& each : ray)
        each /= length;
    return ray;
}

auto TransformMatrix(const model::TransformParams& params) -> Matrix
{
    const float sinX = std::sin(Radians(params.rotateX)), cosX = std::cos(Radians(params.rotateX));
    const float sinY = std::sin(Radians(params.rotateY)), cosY = std::cos(Radians(params.rotateY));
    const float sinZ = std::sin(Radians(params.rotateZ)), cosZ = std::cos(Radians(params.rotateZ));

    // Column by column: where the object's own X, Y and Z axes point once rotated.
    const Vec3 axisX{cosZ * cosY, sinZ * cosY, -sinY};
    const Vec3 axisY{cosZ * sinY * sinX - sinZ * cosX, sinZ * sinY * sinX + cosZ * cosX,
                     cosY * sinX};
    const Vec3 axisZ{cosZ * sinY * cosX + sinZ * sinX, sinZ * sinY * cosX - cosZ * sinX,
                     cosY * cosX};

    const float x = params.scale * params.scaleX;
    const float y = params.scale * params.scaleY;
    const float z = params.scale * params.scaleZ;

    return {axisX[0] * x, axisX[1] * x, axisX[2] * x, 0.0f,         axisY[0] * y, axisY[1] * y,
            axisY[2] * y, 0.0f,         axisZ[0] * z, axisZ[1] * z, axisZ[2] * z, 0.0f,
            params.moveX, params.moveY, params.moveZ, 1.0f};
}

auto MovePoint(const Matrix& matrix, Vec3 point) -> Vec3
{
    Vec3 moved{};
    for (size_t axis = 0; axis < 3; ++axis)
        moved[axis] = matrix[axis] * point[0] + matrix[4 + axis] * point[1] +
                      matrix[8 + axis] * point[2] + matrix[12 + axis];
    return moved;
}

auto TurnDirection(const Matrix& matrix, Vec3 direction) -> Vec3
{
    Vec3 turned{};
    for (size_t axis = 0; axis < 3; ++axis)
        turned[axis] = matrix[axis] * direction[0] + matrix[4 + axis] * direction[1] +
                       matrix[8 + axis] * direction[2];

    const float length = std::sqrt(Dot(turned, turned));
    return {turned[0] / length, turned[1] / length, turned[2] / length};
}

auto DotScale(const Matrix& transform) -> float
{
    float squares = 0.0f;
    for (size_t column = 0; column < 3; ++column)
    {
        for (size_t row = 0; row < 3; ++row)
            squares += transform[column * 4 + row] * transform[column * 4 + row];
    }

    return std::sqrt(squares / 3.0f);
}

} // namespace gv::scene3d

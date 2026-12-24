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

/// A box `size` across, centred on the origin.
auto BoxMesh(Vec3 size) -> std::vector<float>
{
    // Each face: its normal, then two axes along it with u x v = normal, so the corners below run
    // counter-clockwise seen from outside.
    struct Face
    {
        Vec3 normal, u, v;
    };
    constexpr Face kFaces[] = {
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}}, {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}},
        {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}}, {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    };
    constexpr float kCorners[6][2] = {{-1, -1}, {1, -1}, {1, 1}, {-1, -1}, {1, 1}, {-1, 1}};
    std::vector<float> mesh;
    mesh.reserve(36 * kVertexFloats);
    for (const Face& face : kFaces)
    {
        for (const auto& [a, b] : kCorners)
        {
            for (size_t axis = 0; axis < 3; ++axis)
                mesh.push_back((face.normal[axis] + a * face.u[axis] + b * face.v[axis]) * size[axis] * 0.5f);
            mesh.insert(mesh.end(), face.normal.begin(), face.normal.end());
            mesh.push_back((a + 1.0f) * 0.5f);
            mesh.push_back((b + 1.0f) * 0.5f);
        }
    }
    return mesh;
}

} // namespace

auto ShapeKey(const DrawnObject& object) -> std::vector<float>
{
    auto param = [&](const char* name) { return object.params.contains(name) ? object.params.at(name) : 1.0f; };
    if (object.kind == model::NodeType::Box)
        return {param("sizeX"), param("sizeY"), param("sizeZ")};
    return {};
}

auto MeshOf(const DrawnObject& object) -> std::vector<float>
{
    const auto shape = ShapeKey(object);
    return object.kind == model::NodeType::Box ? BoxMesh({shape[0], shape[1], shape[2]}) : std::vector<float>{};
}

auto Forward(const CameraView& camera) -> Vec3
{
    const float turn = Radians(camera.turn);
    const float tilt = Radians(camera.tilt);
    return {std::sin(turn) * std::cos(tilt), std::sin(tilt), -std::cos(turn) * std::cos(tilt)};
}

auto EyeOf(const CameraView& camera, float distance) -> Vec3
{
    const Vec3 forward = Forward(camera);
    return {camera.position[0] + forward[0] * distance, camera.position[1] + forward[1] * distance, camera.position[2] + forward[2] * distance};
}

auto ViewMatrix(const CameraView& camera, Vec3 eye) -> Matrix
{
    // Right is level; up is square to it and to forward.
    const float turn = Radians(camera.turn);
    const float tilt = Radians(camera.tilt);
    const Vec3 forward = Forward(camera);
    const Vec3 right{std::cos(turn), 0.0f, std::sin(turn)};
    const Vec3 up{-std::sin(turn) * std::sin(tilt), std::cos(tilt), std::cos(turn) * std::sin(tilt)};
    return {right[0], up[0], -forward[0], 0.0f, right[1], up[1], -forward[1], 0.0f, right[2], up[2], -forward[2], 0.0f,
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

auto PointThrough(const Matrix& transform, Vec3 point) -> Vec3
{
    Vec3 put{};
    for (size_t row = 0; row < 3; ++row)
        put[row] = transform[row] * point[0] + transform[4 + row] * point[1] +
                   transform[8 + row] * point[2] + transform[12 + row];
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

} // namespace gv::scene3d

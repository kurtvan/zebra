// Drawing a Scene as triangles, the maths (scene3d/Geometry.hpp): meshes and where the camera looks from.

#include "scene3d/Geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using scene3d::Vec3;

namespace {

auto Box(float x, float y, float z) -> scene3d::DrawnObject
{
    return {model::NodeType::Box, "box-1", {{"sizeX", x}, {"sizeY", y}, {"sizeZ", z}}};
}

/// `point` through `matrix`, divided by w.
auto Apply(const scene3d::Matrix& matrix, Vec3 point) -> std::array<float, 4>
{
    std::array<float, 4> out{};
    for (size_t row = 0; row < 4; ++row)
        out[row] = matrix[row] * point[0] + matrix[4 + row] * point[1] + matrix[8 + row] * point[2] + matrix[12 + row];
    return out;
}

} // namespace

TEST_CASE("geometry: a box is 12 triangles facing out, its size across", "[scene3d]")
{
    const auto mesh = scene3d::MeshOf(Box(2.f, 4.f, 6.f));
    REQUIRE(mesh.size() == 36 * scene3d::kVertexFloats);
    for (int triangle = 0; triangle < 12; ++triangle)
    {
        auto vertex = [&](int corner) { return &mesh[static_cast<size_t>((triangle * 3 + corner) * scene3d::kVertexFloats)]; };
        const float* a = vertex(0);
        const float* b = vertex(1);
        const float* c = vertex(2);
        // Counter-clockwise from outside: the edges' cross product points along the normal, and so out.
        const float ab[] = {b[0] - a[0], b[1] - a[1], b[2] - a[2]}, ac[] = {c[0] - a[0], c[1] - a[1], c[2] - a[2]};
        CHECK((ab[1] * ac[2] - ab[2] * ac[1]) * a[3] + (ab[2] * ac[0] - ab[0] * ac[2]) * a[4] + (ab[0] * ac[1] - ab[1] * ac[0]) * a[5] > 0.f);
        CHECK(a[0] * a[3] + a[1] * a[4] + a[2] * a[5] > 0.f);
        for (const float* v : {a, b, c})
        {
            CHECK(std::abs(v[0]) == 1.f);
            CHECK(std::abs(v[1]) == 2.f);
            CHECK(std::abs(v[2]) == 3.f);
        }
    }
}

TEST_CASE("geometry: the camera looks the way it's turned, and flies that way", "[scene3d]")
{
    scene3d::CameraView camera{{0.f, 1.f, 5.f}};
    const auto eye = scene3d::EyeOf(camera, 2.f);
    CHECK(eye == Vec3{0.f, 1.f, 3.f});

    // Straight ahead lands in the middle of the picture, in front of the camera.
    const auto viewProjection = scene3d::Multiply(scene3d::ProjectionMatrix(camera, 1.f), scene3d::ViewMatrix(camera, eye));
    const auto ahead = Apply(viewProjection, {0.f, 1.f, 0.f});
    CHECK_THAT(ahead[0] / ahead[3], WithinAbs(0.0, 1e-5));
    CHECK_THAT(ahead[1] / ahead[3], WithinAbs(0.0, 1e-5));
    CHECK(std::abs(ahead[2] / ahead[3]) < 1.f);
    // Something to the right shows on the right; turned right, it's straight ahead.
    CHECK(Apply(viewProjection, {1.f, 1.f, 0.f})[0] > 0.f);
    camera.turn = 90.f;
    const auto right = Apply(scene3d::ViewMatrix(camera, camera.position), {10.f, 1.f, 5.f});
    CHECK_THAT(right[0], WithinAbs(0.0, 1e-5));
    CHECK_THAT(right[2], WithinAbs(-10.0, 1e-5));
}

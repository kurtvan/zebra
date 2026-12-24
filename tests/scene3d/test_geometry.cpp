// Where a Scene is drawn from (scene3d/Geometry.hpp): the camera's view, perspective and flight.

#include "scene3d/Geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using scene3d::Vec3;

namespace {

/// `point` through `matrix`, divided by w.
auto Apply(const scene3d::Matrix& matrix, Vec3 point) -> std::array<float, 4>
{
    std::array<float, 4> out{};
    for (size_t row = 0; row < 4; ++row)
        out[row] = matrix[row] * point[0] + matrix[4 + row] * point[1] + matrix[8 + row] * point[2] + matrix[12 + row];
    return out;
}

} // namespace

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

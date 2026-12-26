// The course a flying camera takes (scene3d/Flight): straight flight, steering round corners, the
// same at any frame rate, and starting again.

#include "scene3d/Flight.hpp"
#include "scene3d/Geometry.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using namespace gv;
using Catch::Matchers::WithinAbs;
using scene3d::Flight;
using scene3d::WorldPoint;

namespace {

void CheckAt(const Flight& flight, const WorldPoint& expected, double within = 1e-6)
{
    for (size_t axis = 0; axis < 3; ++axis)
        CHECK_THAT(flight.Offset()[axis], WithinAbs(expected[axis], within));
}

/// `degrees` in -180..180, as a Turn slider holds it.
auto AsTurn(float degrees) -> float
{
    return std::remainder(degrees, 360.0f);
}

/// Where a flight gets to in 4 seconds at `rate` frames a second, its turn, tilt and speed swaying.
auto SwayedFlight(int rate) -> Flight
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 0.0);
    for (int frame = 1; frame <= 4 * rate; ++frame)
    {
        const float time = static_cast<float>(frame) / static_cast<float>(rate);
        const float speed = 3.0f + std::sin(time);
        flight.Fly(120.0f * std::sin(time), 30.0f * std::sin(2.0f * time),
                   static_cast<double>(speed) / rate);
    }
    return flight;
}

} // namespace

TEST_CASE("flight: never turned, it is where the straight formula puts it, to the last bit",
          "[scene3d]")
{
    const scene3d::CameraView camera{.position = {1.1f, -2.3f, 5.7f},
                                     .turn = 37.3f,
                                     .tilt = -12.9f};
    const scene3d::Vec3 forward = scene3d::Forward(camera);
    Flight flight;
    double distance = 0.0;
    for (int frame = 0; frame < 5000; ++frame)
    {
        const float timeDelta = 0.0161f + 0.0007f * static_cast<float>(frame % 5);
        const double step = static_cast<double>(1.7f) * timeDelta;
        distance += step;
        flight.Fly(camera.turn, camera.tilt, step);
    }

    const WorldPoint eye = scene3d::EyeOf(camera, flight.Offset());
    for (size_t axis = 0; axis < 3; ++axis)
        CHECK(eye[axis] == camera.position[axis] + forward[axis] * distance);
}

TEST_CASE("flight: a steady turn flies a circle and comes back to its start", "[scene3d]")
{
    // 1 unit and 1 degree a frame: a circle 360 units round, turning right from heading -z.
    const double radius = 180.0 / std::numbers::pi;
    Flight flight;
    flight.Fly(0.0f, 0.0f, 0.0);
    for (int degree = 1; degree <= 90; ++degree)
        flight.Fly(AsTurn(static_cast<float>(degree)), 0.0f, 1.0);
    CheckAt(flight, {radius, 0.0, -radius}, 1e-4);

    // On round, through where Turn wraps from 180 to -180.
    for (int degree = 91; degree <= 360; ++degree)
        flight.Fly(AsTurn(static_cast<float>(degree)), 0.0f, 1.0);
    CheckAt(flight, {0.0, 0.0, 0.0}, 1e-4);
}

TEST_CASE("flight: a steady tilt loops up and over", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 0.0);
    for (int degree = 1; degree <= 80; ++degree)
        flight.Fly(0.0f, static_cast<float>(degree), 1.0);

    const double radius = 180.0 / std::numbers::pi;
    const double end = 80.0 * std::numbers::pi / 180.0;
    CheckAt(flight, {0.0, radius * (1.0 - std::cos(end)), -radius * std::sin(end)}, 1e-4);
}

TEST_CASE("flight: it turns the short way round", "[scene3d]")
{
    Flight flight;
    flight.Fly(-10.0f, 0.0f, 0.0);
    flight.Fly(10.0f, 0.0f, 1.0);
    Flight wrapped;
    wrapped.Fly(170.0f, 0.0f, 0.0);
    wrapped.Fly(-170.0f, 0.0f, 1.0);

    // 20 degrees either way: the chord points midway, a little shorter than the arc.
    CHECK_THAT(flight.Offset()[0], WithinAbs(0.0, 1e-6));
    CHECK(flight.Offset()[2] < -0.99);
    CheckAt(wrapped, {0.0, 0.0, -flight.Offset()[2]}, 1e-5);
}

TEST_CASE("flight: a turn that jumps goes exactly the new way", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 2.0);
    flight.Fly(90.0f, 0.0f, 3.0);
    CheckAt(flight, {3.0, 0.0, -2.0});
}

TEST_CASE("flight: turning while stopped leaves it where it is", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 2.0);
    flight.Fly(20.0f, 0.0f, 0.0);
    CheckAt(flight, {0.0, 0.0, -2.0});
}

TEST_CASE("flight: 30 and 60 frames a second end up in nearly the same place", "[scene3d]")
{
    const Flight slow = SwayedFlight(30);
    const Flight fast = SwayedFlight(60);
    CHECK(std::hypot(slow.Offset()[0], slow.Offset()[2]) > 1.0);
    CheckAt(slow, fast.Offset(), 0.1);
}

TEST_CASE("flight: moving where it started moves the camera that much", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 4.0);
    flight.Fly(90.0f, 0.0f, 4.0);
    scene3d::CameraView camera;
    const WorldPoint before = scene3d::EyeOf(camera, flight.Offset());
    camera.position[0] = 2.0f;
    const WorldPoint after = scene3d::EyeOf(camera, flight.Offset());
    CHECK(after == WorldPoint{before[0] + 2.0, before[1], before[2]});
}

TEST_CASE("flight: a very long flight still moves by small steps", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 1e7);
    flight.Fly(90.0f, 0.0f, 0.01);
    CheckAt(flight, {0.01, 0.0, -1e7}, 1e-7);
}

TEST_CASE("flight: reset goes back to the start and forgets its heading", "[scene3d]")
{
    Flight flight;
    flight.Fly(0.0f, 0.0f, 4.0);
    flight.Reset();
    CheckAt(flight, {0.0, 0.0, 0.0});

    flight.Fly(20.0f, 0.0f, 1.0); // no arc from the heading before
    Flight fresh;
    fresh.Fly(20.0f, 0.0f, 1.0);
    CHECK(flight.Offset() == fresh.Offset());
}

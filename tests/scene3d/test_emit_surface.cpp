// Points on 3D objects' triangles (scene3d/EmitSurface), and the particles that start there
// (scene3d/ParticleLedger): on the surface, spread by area, straight out from it, where it is now.

#include "model/nodes/NodeDef.hpp"
#include "scene3d/EmitSurface.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticleLedger.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <numbers>
#include <vector>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using model::ParticlesParams;
using scene3d::DrawnObject;
using scene3d::EmitSurface;
using scene3d::Particle;
using scene3d::Vec3;

namespace {

constexpr float kPi = std::numbers::pi_v<float>;

auto Box(float x, float y, float z) -> DrawnObject
{
    return {NodeType::Box, "box-1", {{"sizeX", x}, {"sizeY", y}, {"sizeZ", z}}};
}

auto Sphere(float radius) -> DrawnObject
{
    return {NodeType::Sphere, "sphere-1", {{"radius", radius}, {"detail", 48.f}}};
}

auto Placed(DrawnObject object, const model::TransformParams& place) -> DrawnObject
{
    object.transform = scene3d::TransformMatrix(place);
    return object;
}

/// The first `count` particles off `objects`, setting off at speed 1 within `spread`.
auto StartOff(const std::vector<DrawnObject>& objects, int count, float spread = 0.f)
    -> std::vector<Particle>
{
    EmitSurface surface;
    surface.Follow(objects);
    const ParticlesParams settings{.speed = 1.f, .spread = spread};

    std::vector<Particle> particles;
    for (int number = 0; number < count; ++number)
        particles.push_back(
            scene3d::StartParticle(settings, static_cast<std::uint64_t>(number), &surface));
    return particles;
}

auto Length(Vec3 a) -> float
{
    return std::hypot(a[0], a[1], a[2]);
}

auto Dot(Vec3 a, Vec3 b) -> float
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

template<typename Match>
auto ShareOf(const std::vector<Particle>& particles, Match match) -> double
{
    return static_cast<double>(std::ranges::count_if(particles, match)) /
           static_cast<double>(particles.size());
}

} // namespace

TEST_CASE("emit surface: particles start on a box's faces, big ones getting more, and set off "
          "straight out",
          "[particles]")
{
    // Faces: 2 x 1 at front and back, 2 x 3 at top and bottom, 1 x 3 at the sides: 22 in all.
    const auto particles = StartOff({Box(2.f, 1.f, 3.f)}, 20000);
    std::array<int, 3> onFace{};

    for (const Particle& particle : particles)
    {
        const Vec3 half{1.f, 0.5f, 1.5f};
        const Vec3 way = particle.velocity;
        size_t facing = 0;
        for (size_t axis = 1; axis < 3; ++axis)
            facing = std::abs(way[axis]) > std::abs(way[facing]) ? axis : facing;

        ++onFace[facing];
        REQUIRE(std::abs(way[facing]) == Approx(1.f));
        REQUIRE(particle.position[facing] == Approx(std::copysign(half[facing], way[facing])));
        for (size_t axis = 0; axis < 3; ++axis)
            REQUIRE(std::abs(particle.position[axis]) <= half[axis] + 1e-5f);
    }

    CHECK(onFace[0] / 20000.0 == Approx(6.0 / 22.0).margin(0.015));
    CHECK(onFace[1] / 20000.0 == Approx(12.0 / 22.0).margin(0.015));
    CHECK(onFace[2] / 20000.0 == Approx(4.0 / 22.0).margin(0.015));
}

TEST_CASE("emit surface: they cover a sphere evenly, not crowding at its poles", "[particles]")
{
    const auto particles = StartOff({Sphere(2.f)}, 20000);

    for (const Particle& particle : particles)
    {
        // Its flat triangles dip a little inside the true sphere.
        REQUIRE(Length(particle.position) == Approx(2.f).epsilon(0.005));
        REQUIRE(Dot(particle.position, particle.velocity) == Approx(2.f).epsilon(0.005));
    }

    // Slices of a sphere of the same height have the same area.
    for (const float bottom : {-2.f, -1.f, 0.f, 1.f})
    {
        INFO(bottom);
        const double share = ShareOf(particles, [&](const Particle& particle) {
            return particle.position[1] >= bottom && particle.position[1] < bottom + 1.f;
        });
        CHECK(share == Approx(0.25).margin(0.015));
    }
}

TEST_CASE("emit surface: a plane gives off particles from its top, a torus all round its tube",
          "[particles]")
{
    const DrawnObject plane{NodeType::Plane,
                            "plane-1",
                            {{"sizeX", 4.f}, {"sizeZ", 2.f}, {"divisions", 3.f}}};
    for (const Particle& particle : StartOff({plane}, 500))
    {
        REQUIRE(particle.position[1] == 0.f);
        REQUIRE(particle.velocity[1] == Approx(1.f));
    }

    const DrawnObject torus{NodeType::Torus,
                            "torus-1",
                            {{"ringRadius", 2.f}, {"tubeRadius", 0.5f}, {"detail", 64.f}}};
    for (const Particle& particle : StartOff({torus}, 500))
    {
        const auto [x, y, z] = particle.position;
        REQUIRE(std::hypot(std::hypot(x, y) - 2.f, z) == Approx(0.5f).epsilon(0.03));
    }
}

TEST_CASE("emit surface: several objects share the particles by area, each where it is",
          "[particles]")
{
    // Areas 6 and 24, the second made of the first by a Transform.
    const DrawnObject small = Placed(Box(1.f, 1.f, 1.f), {.moveX = -5.f});
    const DrawnObject big = Placed(Box(1.f, 1.f, 1.f), {.moveX = 5.f, .scale = 2.f});
    EmitSurface surface;
    surface.Follow({small, big});
    CHECK(surface.Area() == Approx(30.0));

    const auto particles = StartOff({small, big}, 20000);
    const auto onSmall = [](const Particle& particle) { return particle.position[0] < 0.f; };
    CHECK(ShareOf(particles, onSmall) == Approx(0.2).margin(0.01));
}

TEST_CASE("emit surface: turned, stretched or mirrored, they still set off square to it, outwards",
          "[particles]")
{
    // A box turned an eighth of the way round, then a sphere squashed to a disc and one mirrored.
    const auto turned = StartOff({Placed(Box(1.f, 1.f, 1.f), {.rotateY = 45.f})}, 200);
    for (const Particle& particle : turned)
    {
        const bool offTheTop = std::abs(particle.velocity[1]) > 0.5f;
        if (!offTheTop)
            REQUIRE(std::abs(particle.velocity[0]) == Approx(std::sqrt(0.5f)));
    }

    const model::TransformParams squash{.scaleX = 3.f, .scaleY = 0.25f};
    for (const Particle& particle : StartOff({Placed(Sphere(1.f), squash)}, 500))
    {
        // An ellipsoid's normal is each axis's place over its radius squared.
        const auto [x, y, z] = particle.position;
        const Vec3 normal{x / 9.f, y * 16.f, z};
        REQUIRE(Dot(normal, particle.velocity) / Length(normal) > 0.99f);
    }

    DrawnObject mirrored = Sphere(1.f);
    mirrored.transform[0] = -1.f;
    for (const Particle& particle : StartOff({mirrored}, 200))
        REQUIRE(Dot(particle.position, particle.velocity) > 0.99f);
}

TEST_CASE("emit surface: the spread opens around the surface's own direction", "[particles]")
{
    const auto particles = StartOff({Sphere(1.f)}, 5000, 60.f);
    float widest = 0.f;

    for (const Particle& particle : particles)
    {
        CHECK(Length(particle.velocity) == Approx(1.f));
        const float out = Dot(particle.position, particle.velocity) / Length(particle.position);
        widest = std::max(widest, std::acos(std::min(out, 1.f)) * 180.f / kPi);
    }
    CHECK(widest > 57.f);
    CHECK(widest < 62.f);
}

TEST_CASE("emit surface: it follows an object that grows or spins", "[particles]")
{
    EmitSurface surface;
    surface.Follow({Sphere(1.f)});
    const double before = surface.Area();
    CHECK(before == Approx(4.0 * kPi).epsilon(0.01));

    surface.Follow({Sphere(2.f)});
    CHECK(surface.Area() == Approx(before * 4.0));

    // A thin slab, flat, then stood on its end.
    const DrawnObject slab = Box(4.f, 0.1f, 1.f);
    const auto highest = [](const std::vector<Particle>& particles) {
        return std::ranges::max(particles, {}, [](const Particle& p) { return p.position[1]; })
            .position[1];
    };
    CHECK(highest(StartOff({slab}, 500)) == Approx(0.05f));
    CHECK(highest(StartOff({Placed(slab, {.rotateZ = 90.f})}, 500)) > 1.8f);

    surface.Follow({});
    CHECK(surface.Area() == 0.0);
}

TEST_CASE("emit surface: every node type said to have a surface has triangles, and no other",
          "[particles]")
{
    for (const model::NodeDef& def : model::NodeDefs())
    {
        INFO(def.displayName);
        model::Node node{.type = def.type, .params = def.defaults};
        DrawnObject object{def.type, "node-1"};
        for (const model::ParamDef& param : model::ParamsFor(node))
            object.params[param.name] = param.get(node, param);

        EmitSurface surface;
        surface.Follow({object});
        CHECK(def.hasSurface == (surface.Area() > 0.0));
    }
}

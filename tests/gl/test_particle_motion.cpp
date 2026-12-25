// A Particles node's dots moved on the GPU (scene3d/ParticleSystem): forces, ages, the same run
// twice.

#include "gl/GlTestContext.hpp"
#include "scene3d/ParticleSystem.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <vector>

using namespace gv;
using Catch::Approx;
using model::ParticlesParams;
using scene3d::Particle;
using scene3d::ParticleSystem;

namespace {

/// Still particles from the origin that live long, with no force on them.
auto Calm() -> ParticlesParams
{
    ParticlesParams settings;
    settings.shape = model::EmitShape::Point;
    settings.flow = 100.f;
    settings.speed = 0.f;
    settings.life = 60.f;
    settings.lifeVariation = 0.f;
    settings.drag = 0.f;
    settings.turbulence = 0.f;
    return settings;
}

/// `system`'s particles, oldest first, as the GPU holds them.
auto ReadBack(const ParticleSystem& system) -> std::vector<Particle>
{
    std::vector<Particle> particles;
    glBindBuffer(GL_ARRAY_BUFFER, system.Buffer());

    for (const scene3d::SlotRun& run : system.Runs())
    {
        std::vector<Particle> part(static_cast<size_t>(run.count));
        glGetBufferSubData(GL_ARRAY_BUFFER, run.first * GLintptr{sizeof(Particle)},
                           static_cast<GLsizeiptr>(part.size() * sizeof(Particle)), part.data());
        particles.insert(particles.end(), part.begin(), part.end());
    }

    glBindBuffer(GL_ARRAY_BUFFER, 0);
    return particles;
}

/// `system` moved for `seconds` at `fps`, and its particles after.
auto RunFor(ParticleSystem& system, const ParticlesParams& settings, double seconds, double fps)
    -> std::vector<Particle>
{
    const auto frames = static_cast<int>(std::lround(seconds * fps));
    for (int frame = 0; frame < frames; ++frame)
        system.Advance({.settings = settings}, 1.0 / fps, -1);

    CHECK(glGetError() == GL_NO_ERROR);
    return ReadBack(system);
}

/// The first particle started, `seconds` after the start under `settings`.
auto FirstAfter(const ParticlesParams& settings, double seconds, double fps = 60.0) -> Particle
{
    ParticleSystem system;
    const auto particles = RunFor(system, settings, seconds, fps);
    REQUIRE_FALSE(particles.empty());
    return particles.front();
}

} // namespace

TEST_CASE("particle motion: ages follow the clock, each from its own start", "[gl][particles]")
{
    REQUIRE_GL();
    ParticleSystem system;
    const auto particles = RunFor(system, Calm(), 2.0, 60.0);
    REQUIRE(particles.size() == 200);
    for (size_t i = 0; i < particles.size(); i += 33)
    {
        INFO(i);
        CHECK(particles[i].age == Approx(2.0 - 0.01 * static_cast<double>(i + 1)).margin(1e-3));
        CHECK(particles[i].life == 60.f);
        CHECK(particles[i].position == scene3d::Vec3{}); // nothing pushes them
    }

    system.Reset();
    CHECK(system.Alive() == 0);
    CHECK(ReadBack(system).empty());
}

TEST_CASE("particle motion: gravity pulls down, or up below 0; wind pushes its way",
          "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.gravity = 2.f;
    const Particle fallen = FirstAfter(settings, 1.01, 100.0);
    CHECK(fallen.age == Approx(1.f).margin(1e-3));
    CHECK(fallen.position[1] == Approx(-1.f).margin(0.01)); // half of 2, times 1 s squared
    CHECK(fallen.velocity[1] == Approx(-2.f).margin(0.01));
    CHECK(fallen.position[0] == 0.f);

    settings.gravity = -2.f;
    CHECK(FirstAfter(settings, 1.01, 100.0).position[1] == Approx(1.f).margin(0.01));

    settings.gravity = 0.f;
    settings.windX = 1.f;
    settings.windY = 2.f;
    settings.windZ = -4.f;
    const Particle blown = FirstAfter(settings, 1.01, 100.0);
    CHECK(blown.position[0] == Approx(0.5f).margin(0.01));
    CHECK(blown.position[1] == Approx(1.f).margin(0.01));
    CHECK(blown.position[2] == Approx(-2.f).margin(0.02));
}

TEST_CASE("particle motion: drag slows them, and gives a falling one a steady speed",
          "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.speed = 1.f;
    settings.spread = 0.f;
    settings.drag = 2.f;
    const Particle slowed = FirstAfter(settings, 1.01, 100.0);
    CHECK(slowed.velocity[1] == Approx(std::exp(-2.f)).margin(0.005));
    CHECK(slowed.position[1] == Approx((1.f - std::exp(-2.f)) / 2.f).margin(0.005));

    settings.gravity = 6.f;
    CHECK(FirstAfter(settings, 5.0).velocity[1] == Approx(-3.f).margin(0.01));
}

TEST_CASE("particle motion: the same path at any frame rate", "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.speed = 3.f;
    settings.gravity = 4.f;
    settings.windX = 1.f;
    settings.drag = 0.7f;
    const Particle smooth = FirstAfter(settings, 2.0, 120.0);
    const Particle rough = FirstAfter(settings, 2.0, 10.0);
    for (size_t axis = 0; axis < 3; ++axis)
        CHECK(rough.position[axis] == Approx(smooth.position[axis]).margin(0.002));
}

TEST_CASE("particle motion: turbulence spreads them about, without bunching or drifting off",
          "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.shape = model::EmitShape::Box;
    settings.sizeX = settings.sizeY = settings.sizeZ = 8.f;
    settings.flow = 4000.f;
    ParticleSystem still;
    const auto before = RunFor(still, settings, 1.0, 60.0);

    settings.turbulence = 1.f;
    ParticleSystem stirred;
    const auto after = RunFor(stirred, settings, 1.0, 60.0);
    REQUIRE(after.size() == before.size());

    double push = 0.0;
    std::array<double, 3> mean{};
    for (size_t i = 0; i < after.size(); ++i)
    {
        double squared = 0.0;
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const double velocity = after[i].velocity[axis];
            squared += velocity * velocity;
            mean[axis] += velocity / static_cast<double>(after.size());
        }
        push += std::sqrt(squared) / after[i].age / static_cast<double>(after.size());
    }

    // An amount of 1 pushes about as hard as a gravity of 1, and no way more than another.
    CHECK(push > 0.4);
    CHECK(push < 1.6);
    for (const double axis : mean)
        CHECK(std::abs(axis) < 0.1);
}

TEST_CASE("particle motion: changing how fast the swirls change never makes them jump",
          "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.shape = model::EmitShape::Box;
    settings.turbulence = 1.f;
    settings.turbulenceSpeed = 2.f;
    ParticleSystem system;
    const auto before = RunFor(system, settings, 5.0, 60.0);
    const auto steady = RunFor(system, settings, 1.0 / 60.0, 60.0);

    settings.turbulenceSpeed = 4.f; // as time times speed, the swirls would leap ten sizes on
    const auto faster = RunFor(system, settings, 1.0 / 60.0, 60.0);
    REQUIRE(faster.size() >= before.size());

    double push = 0.0;
    double jump = 0.0;
    for (size_t i = 0; i < before.size(); ++i)
    {
        for (size_t axis = 0; axis < 3; ++axis)
        {
            const double was = steady[i].velocity[axis] - before[i].velocity[axis];
            const double is = faster[i].velocity[axis] - steady[i].velocity[axis];
            push += std::abs(was);
            jump += std::abs(is - was);
        }
    }

    CHECK(push > 0.0);
    CHECK(jump < 0.4 * push);
}

TEST_CASE("particle motion: two stepped runs are the same to the bit; another seed isn't",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings; // as a new node: turbulence, drag, a box
    ParticleSystem first, second;
    const auto once = RunFor(first, settings, 3.0, 60.0);
    RunFor(second, settings, 0.5, 60.0);
    second.Reset();
    const auto twice = RunFor(second, settings, 3.0, 60.0);
    REQUIRE(once.size() > 1000);
    CHECK(once == twice);

    settings.seed = 5.f;
    ParticleSystem other;
    CHECK_FALSE(RunFor(other, settings, 3.0, 60.0) == once);
}

TEST_CASE("particle motion: drawn twice in a frame, they move once", "[gl][particles]")
{
    REQUIRE_GL();
    ParticleSystem system;
    for (const long long frame : {1, 1, 2, 2, 2})
        system.Advance({.settings = Calm()}, 0.1, frame);
    CHECK(system.Alive() == 20);
    CHECK(ReadBack(system).front().age == Approx(0.19f));
}

TEST_CASE("particle motion: the ring wraps and grows without losing any", "[gl][particles]")
{
    REQUIRE_GL();
    auto settings = Calm();
    settings.flow = 6000.f;
    settings.mostAtOnce = 400.f; // a ring of 1024: 100 a frame wraps it many times
    settings.windX = 1.f;
    ParticleSystem system;
    const auto capped = RunFor(system, settings, 1.0, 60.0);
    REQUIRE(capped.size() == 400);
    for (size_t i = 1; i < capped.size(); ++i)
    {
        REQUIRE(capped[i].age < capped[i - 1].age);
        REQUIRE(capped[i].position[0] <= capped[i - 1].position[0]);
    }

    settings.flow = 0.f;
    settings.mostAtOnce = 20000.f;
    const auto grown = RunFor(system, settings, 1.0 / 60.0, 60.0);
    REQUIRE(grown.size() == 400);
    for (size_t i = 0; i < grown.size(); ++i)
        REQUIRE(grown[i].age == Approx(capped[i].age + 1.0 / 60.0).margin(1e-4));
}

// Which particles are alive (scene3d/ParticleLedger): how many start, where, how long they live,
// the cap.

#include "model/Graph.hpp"
#include "scene3d/EmitSurface.hpp"
#include "scene3d/ParticleLedger.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <vector>

using namespace gv;
using Catch::Approx;
using model::EmitShape;
using model::ParticlesParams;
using scene3d::Particle;
using scene3d::ParticleLedger;
using scene3d::SlotRun;

namespace {

/// Advances `ledger` by `frames` frames at `fps`.
void Run(ParticleLedger& ledger, const ParticlesParams& settings, int frames, double fps)
{
    for (int frame = 0; frame < frames; ++frame)
        ledger.Advance(settings, 1.0 / fps);
}

/// The first `count` particles `settings` start.
auto FirstOf(const ParticlesParams& settings, int count) -> std::vector<Particle>
{
    std::vector<Particle> particles;
    for (int number = 0; number < count; ++number)
        particles.push_back(scene3d::StartParticle(settings, static_cast<std::uint64_t>(number)));
    return particles;
}

auto Speed(const Particle& particle) -> float
{
    return std::hypot(particle.velocity[0], particle.velocity[1], particle.velocity[2]);
}

} // namespace

TEST_CASE("particle ledger: a flow starts as many a second at any frame rate", "[particles]")
{
    const ParticlesParams settings{.flow = 90.5f, .life = 60.f, .lifeVariation = 0.f};

    for (const double fps : {10.0, 24.0, 60.0, 144.0})
    {
        INFO(fps);
        ParticleLedger ledger;
        Run(ledger, settings, static_cast<int>(fps) * 4, fps);
        CHECK(ledger.End() == 362);
        CHECK(ledger.Alive() == 362);
    }
}

TEST_CASE("particle ledger: each particle starts at its own moment within the frame", "[particles]")
{
    const ParticlesParams settings{.flow = 4.f, .life = 60.f};
    ParticleLedger ledger;
    ledger.Advance(settings, 0.875);
    REQUIRE(ledger.Started().size() == 3); // due at 0.25, 0.5 and 0.75 s
    CHECK(ledger.StartedAgo()[0] == Approx(0.625f));
    CHECK(ledger.StartedAgo()[2] == Approx(0.125f));

    ledger.Advance(settings, 0.25); // to 1.125 s: one due at 1 s
    REQUIRE(ledger.Started().size() == 1);
    CHECK(ledger.StartedAgo()[0] == Approx(0.125f));

    ledger.Advance(settings, 0.0); // a paused clock starts none
    CHECK(ledger.Started().empty());

    ledger.Advance({.flow = 0.f}, 10.0);
    CHECK(ledger.Started().empty());
}

TEST_CASE("particle ledger: particles die when their life is over, so alive is flow times life",
          "[particles]")
{
    ParticlesParams settings{.flow = 100.f, .life = 2.f, .lifeVariation = 0.f};
    ParticleLedger ledger;
    Run(ledger, settings, 60, 60.0);
    CHECK(ledger.Alive() == 100);
    Run(ledger, settings, 300, 60.0);
    CHECK(std::abs(ledger.Alive() - 200) <= 1);
    CHECK(std::abs(static_cast<int>(ledger.End() - ledger.Oldest()) - 200) <= 1);

    // Nothing new: the last is gone a life later.
    settings.flow = 0.f;
    Run(ledger, settings, 119, 60.0);
    CHECK(ledger.Alive() > 0);
    Run(ledger, settings, 2, 60.0);
    CHECK(ledger.Alive() == 0);
    CHECK(ledger.Oldest() == ledger.End());
}

TEST_CASE("particle ledger: life variation makes some die sooner", "[particles]")
{
    const ParticlesParams settings{.life = 4.f, .lifeVariation = 0.5f};
    const auto particles = FirstOf(settings, 1000);
    const auto [shortest, longest] = std::ranges::minmax(particles, {}, &Particle::life);
    CHECK(shortest.life >= 2.f);
    CHECK(shortest.life < 2.05f);
    CHECK(longest.life <= 4.f);
    CHECK(longest.life > 3.95f);

    // Those that died between living ones count as dead, and don't push living ones out.
    ParticlesParams varied{.flow = 1000.f, .mostAtOnce = 5000.f, .life = 2.f, .lifeVariation = 1.f};
    ParticleLedger ledger;
    Run(ledger, varied, 600, 60.0);
    CHECK(ledger.Alive() == Approx(1000).margin(60));
    CHECK(ledger.End() - ledger.Oldest() > 1500);
}

TEST_CASE("particle ledger: at the cap, the oldest make way", "[particles]")
{
    ParticlesParams settings{.flow = 600.f,
                             .mostAtOnce = 100.f,
                             .life = 10.f,
                             .lifeVariation = 0.f};
    ParticleLedger ledger;

    for (int frame = 0; frame < 120; ++frame)
    {
        ledger.Advance(settings, 1.0 / 60.0);
        REQUIRE(ledger.Alive() <= 100);
    }
    CHECK(ledger.Alive() == 100);
    CHECK(ledger.End() == 1200);
    CHECK(ledger.Oldest() == 1100);

    // More due in one frame than fit: only the last of them start.
    ledger.Advance(settings, 1.0);
    CHECK(ledger.Alive() == 100);
    CHECK(ledger.Started().size() == 100);
    CHECK(ledger.End() == 1800);

    // Lowered while running, it holds at once; raised, it fills up again.
    settings.mostAtOnce = 10.f;
    ledger.Advance(settings, 1.0 / 60.0);
    CHECK(ledger.Alive() == 10);
    settings.mostAtOnce = 200.f;
    Run(ledger, settings, 60, 60.0);
    CHECK(ledger.Alive() == 200);
}

TEST_CASE("particle ledger: only a higher cap makes more room, and it keeps who's alive",
          "[particles]")
{
    ParticlesParams settings{.flow = 6000.f,
                             .mostAtOnce = 500.f,
                             .life = 10.f,
                             .lifeVariation = 0.f};
    ParticleLedger ledger;
    Run(ledger, settings, 30, 60.0);
    CHECK(ledger.Capacity() == 1024);

    settings.flow = 60000.f;
    settings.life = 60.f;
    ledger.Advance(settings, 1.0 / 60.0);
    CHECK(ledger.Capacity() == 1024);

    settings.flow = 0.f;
    settings.mostAtOnce = 5000.f;
    ledger.Advance(settings, 1.0 / 60.0);
    CHECK(ledger.Capacity() == 16384);
    CHECK(ledger.Alive() == 500);

    settings.mostAtOnce = 500.f;
    ledger.Advance(settings, 1.0 / 60.0);
    CHECK(ledger.Capacity() == 16384); // it never shrinks, so a wire moving it doesn't churn memory
}

TEST_CASE("particle ledger: they start inside their shape", "[particles]")
{
    ParticlesParams settings{.shape = EmitShape::Box, .x = 5.f, .y = 1.f, .z = -2.f};
    settings.sizeX = 4.f;
    settings.sizeY = 0.f;
    settings.sizeZ = 2.f;
    float left = 100.f, right = -100.f;
    for (const Particle& particle : FirstOf(settings, 1000))
    {
        CHECK(std::abs(particle.position[0] - 5.f) <= 2.f);
        CHECK(particle.position[1] == 1.f);
        CHECK(std::abs(particle.position[2] + 2.f) <= 1.f);
        left = std::min(left, particle.position[0]);
        right = std::max(right, particle.position[0]);
    }
    CHECK(left < 3.1f); // all over it, not just the middle
    CHECK(right > 6.9f);

    settings = {.shape = EmitShape::Sphere, .sizeX = 2.f, .sizeY = 2.f, .sizeZ = 2.f};
    int inner = 0;
    for (const Particle& particle : FirstOf(settings, 4000))
    {
        const auto& at = particle.position;
        const float radius = std::hypot(at[0], at[1], at[2]);
        CHECK(radius <= 1.0001f);
        inner += radius < 0.5f ? 1 : 0;
    }
    CHECK(inner == Approx(500).margin(80)); // spread evenly: an eighth of the volume

    settings = {.shape = EmitShape::Point, .x = 1.f, .y = 2.f, .z = 3.f};
    CHECK(scene3d::StartParticle(settings, 7).position == scene3d::Vec3{1.f, 2.f, 3.f});
}

TEST_CASE("particle ledger: they set off at the starting speed, within the spread of straight up",
          "[particles]")
{
    ParticlesParams settings{.speed = 3.f, .spread = 0.f};
    CHECK(scene3d::StartParticle(settings, 0).velocity[1] == Approx(3.f));

    settings.spread = 30.f;
    const float lowest = 3.f * std::cos(30.f * 3.14159265f / 180.f);
    for (const Particle& particle : FirstOf(settings, 500))
    {
        CHECK(Speed(particle) == Approx(3.f));
        CHECK(particle.velocity[1] >= lowest - 0.001f);
    }

    settings.spread = 180.f;
    const auto everyWay = FirstOf(settings, 2000);
    const auto down =
        std::ranges::count_if(everyWay, [](const Particle& p) { return p.velocity[1] < 0.f; });
    CHECK(down == Approx(1000).margin(120));
}

TEST_CASE("particle ledger: the same seed starts the same particles, another seed others",
          "[particles]")
{
    ParticlesParams settings;
    ParticleLedger first, second;
    Run(first, settings, 100, 60.0);
    Run(second, settings, 40, 60.0);
    second.Reset();
    CHECK(second.Alive() == 0);
    Run(second, settings, 100, 60.0);
    REQUIRE_FALSE(first.Started().empty());
    CHECK(std::ranges::equal(first.Started(), second.Started()));
    CHECK(first.Alive() == second.Alive());

    // At another frame rate, too: particle 10 is the same one.
    const Particle tenth = scene3d::StartParticle(settings, 10);
    settings.seed = 1.f;
    CHECK_FALSE(scene3d::StartParticle(settings, 10) == tenth);
}

TEST_CASE("particle ledger: slots in use are at most two runs of the ring", "[particles]")
{
    using Runs = std::vector<SlotRun>;
    const auto runsOf = [](std::uint64_t begin, std::uint64_t end, int capacity) {
        const auto runs = scene3d::SlotRunsOf(begin, end, capacity);
        return Runs(runs.begin(), runs.end());
    };

    CHECK(runsOf(3, 3, 8).empty());
    CHECK(runsOf(0, 5, 0).empty());
    CHECK(runsOf(2, 6, 8) == Runs{{2, 4}});
    CHECK(runsOf(6, 11, 8) == Runs{{6, 2}, {0, 3}});
    CHECK(runsOf(16, 24, 8) == Runs{{0, 8}});
}

TEST_CASE("particle ledger: a burst starts all at once, after the frame's flow", "[particles]")
{
    const ParticlesParams settings{.flow = 10.f, .life = 60.f};
    ParticleLedger ledger;
    ledger.Advance(settings, 0.35, {.burst = 200});
    REQUIRE(ledger.Started().size() == 203);
    CHECK(ledger.StartedAgo()[2] == Approx(0.05f));
    CHECK(ledger.StartedAgo()[3] == 0.f);
    CHECK(ledger.StartedAgo()[202] == 0.f);
    CHECK(ledger.Alive() == 203);

    ledger.Advance({.flow = 0.f}, 0.1);
    CHECK(ledger.Started().empty());
    ledger.Advance({.flow = 0.f}, 0.0, {.burst = 7}); // bursts only, even while the clock's paused
    CHECK(ledger.Started().size() == 7);
}

TEST_CASE("particle ledger: bursts overlap while they live, then the oldest make way at the cap",
          "[particles]")
{
    const ParticlesParams settings{.flow = 0.f,
                                   .mostAtOnce = 250.f,
                                   .life = 2.f,
                                   .lifeVariation = 0.f};
    ParticleLedger ledger;
    ledger.Advance(settings, 0.5, {.burst = 100});
    ledger.Advance(settings, 0.5, {.burst = 100});
    CHECK(ledger.Alive() == 200);
    ledger.Advance(settings, 0.5, {.burst = 100});
    CHECK(ledger.Alive() == 250);
    CHECK(ledger.Oldest() == 50); // half the first burst

    ledger.Advance(settings, 0.5, {.burst = 1000}); // more than there's room for
    CHECK(ledger.Alive() == 250);
    CHECK(ledger.Started().size() == 250);
    CHECK(ledger.End() == 1300);

    ledger.Advance(settings, 2.0);
    CHECK(ledger.Alive() == 0);
}

TEST_CASE("particle ledger: a surface shrunk to nothing gives off none, and owes none after",
          "[particles]")
{
    const ParticlesParams settings{.flow = 100.f, .life = 60.f};
    const scene3d::EmitSurface nothing;
    ParticleLedger ledger;
    ledger.Advance(settings, 1.0, {.burst = 50, .surface = &nothing});
    CHECK(ledger.Started().empty());
    CHECK(ledger.Alive() == 0);

    ledger.Advance(settings, 0.1);
    CHECK(ledger.Started().size() == 10);
}

namespace {

/// Where the field `formula` of an Expression node says, read where `place` puts the dots.
auto Where(const std::string& formula, const scene3d::Matrix& place = scene3d::kIdentity)
    -> scene3d::ParticleField
{
    model::Graph graph;
    const std::string id = model::AddNode(graph, model::NodeType::Expression, 0.f, 0.f);
    model::ParamsOf<model::ExpressionParams>(*graph.Find(id)).formula = formula;

    scene3d::ParticleField where{.program = field::Compile(graph, id), .place = place};
    REQUIRE(where.program.error.empty());
    where.uniforms = field::UniformValues(where.program, graph, {});
    return where;
}

/// The particles one burst of `count` starts where `where` lets it.
auto BurstWhere(const ParticlesParams& settings,
                const scene3d::ParticleField* where,
                int count,
                const scene3d::EmitSurface* surface = nullptr) -> std::vector<Particle>
{
    ParticleLedger ledger;
    ledger.Advance(settings, 0.0, {.burst = count, .surface = surface, .where = where});
    return {ledger.Started().begin(), ledger.Started().end()};
}

auto BigBox() -> ParticlesParams
{
    return {.shape = EmitShape::Box, .flow = 0.f, .sizeX = 2.f, .sizeY = 2.f, .sizeZ = 2.f};
}

} // namespace

TEST_CASE("particle ledger: Where at 0 over half the shape starts none there, and as many in all",
          "[particles]")
{
    const scene3d::ParticleField where = Where("x");
    const auto dots = BurstWhere(BigBox(), &where, 2000);

    CHECK(dots.size() == 2000);
    CHECK(std::ranges::all_of(dots, [](const Particle& dot) { return dot.position[0] > 0.f; }));
    CHECK(BurstWhere(BigBox(), &where, 2000) == dots); // the same places every time
}

TEST_CASE(
    "particle ledger: nothing wired into Where, or 1 everywhere, leaves the places as they were",
    "[particles]")
{
    const scene3d::ParticleField everywhere = Where("1");
    const auto plain = BurstWhere(BigBox(), nullptr, 100);

    CHECK(plain == FirstOf(BigBox(), 100));
    CHECK(BurstWhere(BigBox(), &everywhere, 100) == plain);
}

TEST_CASE("particle ledger: the number is the chance, read where the dots are in the scene",
          "[particles]")
{
    // A quarter on one side of x = 0, always on the other.
    const scene3d::ParticleField uneven = Where("0.625 - 0.375 * sign(x)");
    const auto dots = BurstWhere(BigBox(), &uneven, 4000);
    const auto right =
        std::ranges::count_if(dots, [](const Particle& dot) { return dot.position[0] > 0.f; });
    CHECK(static_cast<double>(right) / static_cast<double>(dots.size()) ==
          Approx(0.2).margin(0.03));

    scene3d::Matrix moved = scene3d::kIdentity;
    moved[12] = 10.f;
    const scene3d::ParticleField there = Where("x - 10", moved);
    const auto placed = BurstWhere(BigBox(), &there, 500);
    CHECK(placed.size() == 500);
    CHECK(std::ranges::all_of(placed, [](const Particle& dot) { return dot.position[0] > 0.f; }));
}

TEST_CASE("particle ledger: off a ball, Where keeps them to its top", "[particles]")
{
    scene3d::DrawnObject ball{.kind = model::NodeType::Sphere};
    ball.params = {{"radius", 1.f}, {"detail", 32.f}};
    scene3d::EmitSurface surface;
    surface.Follow({ball});

    const scene3d::ParticleField top = Where("(y - 0.7) * 100");
    const auto dots = BurstWhere(BigBox(), &top, 1000, &surface);

    CHECK(dots.size() == 1000);
    CHECK(std::ranges::all_of(dots, [](const Particle& dot) { return dot.position[1] > 0.7f; }));
}

TEST_CASE("particle ledger: with Where 0 everywhere none start, however many are asked for",
          "[particles]")
{
    const scene3d::ParticleField nowhere = Where("0");
    ParticlesParams settings = BigBox();
    settings.flow = 100000.f;
    settings.mostAtOnce = 500000.f;

    ParticleLedger ledger;
    ledger.Advance(settings, 1.0, {.burst = 500000, .where = &nowhere});

    CHECK(ledger.Alive() == 0);
    CHECK(ledger.Started().empty());
    CHECK(ledger.Refused());

    ledger.Advance(settings, 0.01); // Where unwired: they start again
    CHECK(ledger.Alive() == 1000);
    CHECK_FALSE(ledger.Refused());
}

TEST_CASE("particle ledger: one Advance reads Where only so often, so a huge burst is cut short",
          "[particles]")
{
    const scene3d::ParticleField everywhere = Where("1");
    ParticlesParams settings = BigBox();
    settings.mostAtOnce = 100000.f;

    CHECK(BurstWhere(settings, &everywhere, 50000).size() == scene3d::kMostFieldReads);
}

TEST_CASE("particle ledger: a burst past the cap that Where refuses leaves the live ones",
          "[particles]")
{
    const scene3d::ParticleField nowhere = Where("0");
    ParticlesParams settings = BigBox();
    settings.mostAtOnce = 100.f;

    ParticleLedger ledger;
    ledger.Advance(settings, 0.0, {.burst = 100});
    ledger.Advance(settings, 0.01, {.burst = 200, .where = &nowhere});

    CHECK(ledger.Alive() == 100);
}

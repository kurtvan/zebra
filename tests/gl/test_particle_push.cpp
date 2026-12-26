// A field pushing a Particles node's dots (scene3d/ParticlePush, ParticleSystem): downhill, in
// swirls, read where they are in the scene, and what can't throw them out of it.

#include "gl/FieldPatch.hpp"
#include "gl/GlTestContext.hpp"
#include "gl/ParticleRun.hpp"
#include "gl/TestLane.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticlePush.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <string>
#include <utility>
#include <vector>

using namespace gv;
using Catch::Approx;
using model::ParticlesParams;
using model::PushMode;
using scene3d::Particle;
using scene3d::ParticleStream;
using scene3d::Vec3;
using test::ReadBack;

namespace {

/// `settings`' dots, pushed by the field of `node` in `patch`.
auto PushedByNode(const ParticlesParams& settings,
                  const test::Patch& patch,
                  const std::string& node) -> ParticleStream
{
    scene3d::FieldPush push{.program = field::Compile(patch.graph, node)};
    REQUIRE(push.program.error.empty());
    push.uniforms = field::UniformValues(push.program, patch.graph, {});
    return {.settings = settings, .push = std::move(push)};
}

/// `settings`' dots, pushed by the field of an Expression node's `formula`.
auto PushedBy(const ParticlesParams& settings, const std::string& formula) -> ParticleStream
{
    test::Patch patch;
    const std::string id = patch.Add(model::NodeType::Expression);
    model::ParamsOf<model::ExpressionParams>(*patch.graph.Find(id)).formula = formula;
    return PushedByNode(settings, patch, id);
}

auto PushedByNoise(const ParticlesParams& settings, bool threeD = true) -> ParticleStream
{
    test::Patch patch;
    const std::string id = patch.Add(model::NodeType::Noise);
    patch.graph.Find(id)->params = model::NoiseParams{.threeD = threeD, .scale = 1.f};
    return PushedByNode(settings, patch, id);
}

/// A node's dots with their own cache of shaders, as a lane keeps them.
struct PushedDots {
    explicit PushedDots(const ParticleStream& stream)
    {
        Rewire(stream);
    }
    void Rewire(const ParticleStream& stream)
    {
        const auto shader = scene3d::ParticlePushShaderFor(shaders, stream);
        REQUIRE((shader == nullptr || shader->Ok()));
        system.PushWith(shader, stream);
    }
    /// A burst of `stream`'s started, then moved for `seconds`.
    auto Run(ParticleStream stream, double seconds, double fps = 60.0) -> std::vector<Particle>
    {
        stream.burst = static_cast<int>(stream.settings.burstSize);
        system.Advance(stream, 0.0, -1);
        stream.burst = 0;

        const auto frames = static_cast<int>(std::lround(seconds * fps));
        for (int frame = 0; frame < frames; ++frame)
            system.Advance(stream, 1.0 / fps, -1);

        CHECK(glGetError() == GL_NO_ERROR);
        return ReadBack(system);
    }

    scene3d::ParticlePushShaders shaders;
    scene3d::ParticleSystem system;
};

auto Run(const ParticleStream& stream, double seconds, double fps = 60.0) -> std::vector<Particle>
{
    return PushedDots(stream).Run(stream, seconds, fps);
}

/// Still dots, all started at once anywhere in a box `size` across round the origin.
auto BoxOfDots(float size, int count) -> ParticlesParams
{
    return {.flow = 0.f,
            .burstSize = static_cast<float>(count),
            .mostAtOnce = 100000.f,
            .sizeX = size,
            .sizeY = size,
            .sizeZ = size,
            .speed = 0.f,
            .life = 60.f,
            .lifeVariation = 0.f,
            .drag = 0.f,
            .turbulence = 0.f};
}

auto DistanceBetween(const Vec3& a, const Vec3& b) -> double
{
    return std::hypot(a[0] - b[0], a[1] - b[1], a[2] - b[2]);
}

/// How unevenly `dots` fill the middle of their box: how much the count in half-unit cells varies,
/// compared with dots thrown in at random (1).
auto Bunching(const std::vector<Particle>& dots) -> double
{
    std::array<double, 512> counts{}; // 8 cells each way, over -2 to 2
    for (const Particle& dot : dots)
    {
        const auto& at = dot.position;
        const auto cell = [&](size_t axis) { return static_cast<size_t>((at[axis] + 2.f) * 2.f); };
        const bool isInside = std::ranges::all_of(at, [](float x) { return std::abs(x) < 2.f; });

        if (isInside)
            counts[cell(0) * 64 + cell(1) * 8 + cell(2)] += 1.0;
    }

    double sum = 0.0, squares = 0.0;
    for (const double count : counts)
    {
        sum += count;
        squares += count * count;
    }
    return squares / sum - sum / 512.0; // the variance over the mean
}

/// How far `dots` have gone from `start` along unit direction `way`: the root of the mean square.
auto SpreadAlong(const std::vector<Particle>& dots,
                 const std::vector<Particle>& start,
                 const Vec3& way) -> double
{
    double squares = 0.0;
    for (size_t i = 0; i < dots.size(); ++i)
    {
        double along = 0.0;
        for (size_t axis = 0; axis < 3; ++axis)
            along += (dots[i].position[axis] - start[i].position[axis]) * way[axis];

        squares += along * along;
    }
    return std::sqrt(squares / static_cast<double>(dots.size()));
}

} // namespace

TEST_CASE("particle push: downhill gathers them at the field's low point in the scene",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(4.f, 200);
    settings.drag = 2.f;
    settings.pushAmount = 4.f;
    auto stream = PushedBy(settings, "sqrt((x - 1)^2 + (y - 0.5)^2 + z^2)");
    const Vec3 low{1.f, 0.5f, 0.f};
    const auto carried =
        scene3d::TransformMatrix({.moveX = 1.f, .rotateX = 40.f, .rotateZ = 90.f, .scale = 2.f});
    for (const auto& place : {scene3d::kIdentity, carried})
    {
        stream.push->place = place;
        for (const Particle& dot : Run(stream, 10.0))
            CHECK(DistanceBetween(scene3d::MovePoint(place, dot.position), low) < 0.1);
    }

    // Flattened to nothing: there's no way back from the scene, so no push.
    stream.push->place = scene3d::Matrix{};
    CHECK(Run(stream, 1.0).front().velocity == Vec3{});
}

TEST_CASE("particle push: swirls keep them spread out, where downhill bunches them",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(10.f, 60000);
    settings.drag = 2.f;
    settings.pushAmount = 2.f;
    const double downhill = Bunching(Run(PushedByNoise(settings), 4.0));

    settings.pushMode = PushMode::Swirl;
    const double swirled = Bunching(Run(PushedByNoise(settings), 4.0, 30.0));
    INFO("downhill " << downhill << ", swirled " << swirled);
    CHECK(swirled < 1.3);
    CHECK(downhill > 10.0);
}

TEST_CASE("particle push: swirls carry them as far every way, and every way round a 2D field",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(8.f, 20000);
    settings.pushMode = PushMode::Swirl;

    for (const bool threeD : {true, false})
    {
        const auto stream = PushedByNoise(settings, threeD);
        const auto start = Run(stream, 0.0);
        const auto dots = Run(stream, 4.0);
        std::vector<double> spreads;
        for (const Vec3& way : {Vec3{1.f, 0.f, 0.f}, Vec3{0.f, 1.f, 0.f}, Vec3{0.f, 0.f, 1.f},
                                Vec3{0.577f, 0.577f, 0.577f}, Vec3{0.577f, -0.577f, 0.577f}})
            spreads.push_back(SpreadAlong(dots, start, way));

        const auto [least, most] = std::ranges::minmax(spreads);
        INFO("3D " << threeD << ": " << least << " to " << most);
        CHECK(least > 0.4);
        CHECK(most < (threeD ? 1.3 : 2.6) * least); // a 2D field moves them furthest along Z
    }
}

TEST_CASE("particle push: as hard as the slope, up to a limit, beside gravity; a flat field or one "
          "with no finite slope doesn't push",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(0.f, 1);
    settings.x = 1.f;
    settings.gravity = 4.f;
    const auto movedBy = [&](const char* formula) {
        INFO(formula);
        const Vec3 position = Run(PushedBy(settings, formula), 0.5)[0].position;
        CHECK(position[1] == Approx(-0.5f).margin(2e-3));
        return position[0] - 1.f;
    };

    settings.pushAmount = 2.f;
    CHECK(movedBy("x") == Approx(-0.25f).margin(1e-3));
    settings.pushAmount = -2.f;
    CHECK(movedBy("x") == Approx(0.25f).margin(1e-3));
    CHECK(movedBy("1000 * x") == Approx(0.25f * scene3d::kSteepestPush).margin(1e-2));

    for (const PushMode mode : {PushMode::Downhill, PushMode::Swirl})
    {
        settings.pushMode = mode;
        for (const char* formula : {"1", "exp(200 * x)", "exp(200 * x) - exp(300 * x)"})
            CHECK(movedBy(formula) == 0.f);
    }
}

TEST_CASE("particle push: with no drag, a swing across a valley never grows", "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(0.f, 1);
    settings.x = 0.5f;
    settings.pushAmount = 5.f;

    const Particle dot = Run(PushedBy(settings, "x^2"), 20.0, 30.0)[0];
    const float speed = dot.velocity[0] / std::sqrt(10.f); // as a distance along the swing
    CHECK(std::hypot(dot.position[0], speed) == Approx(0.5f).margin(0.03));
}

TEST_CASE("particle push: two stepped runs are the same to the bit, a pause changes nothing, and "
          "at 0 they move as with no field",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings; // as a new node: turbulence, drag, a box, a flow
    settings.pushMode = PushMode::Swirl;
    const auto stream = PushedByNoise(settings);
    PushedDots paused(stream);
    paused.Run(stream, 2.0);

    const auto before = ReadBack(paused.system);
    paused.system.Advance(stream, 0.0, -1);
    CHECK(ReadBack(paused.system) == before);
    CHECK(Run(stream, 2.0) == before);

    settings.pushAmount = 0.f;
    CHECK(Run(PushedByNoise(settings), 2.0) == Run({.settings = settings}, 2.0));
}

TEST_CASE("particle push: a setting keeps the shader; rewiring swaps it, and they stay put",
          "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams settings = BoxOfDots(1.f, 10);
    PushedDots dots(PushedByNoise(settings));

    settings.pushAmount = 3.f;
    settings.pushMode = PushMode::Swirl;
    auto moved = PushedByNoise(settings);
    moved.push->uniforms[0] = 2.f;
    dots.Rewire(moved);
    CHECK(dots.shaders.size() == 1);

    const auto before = dots.Run(moved, 1.0);
    dots.Rewire(PushedBy(settings, "x"));
    CHECK(dots.shaders.size() == 2);
    CHECK(ReadBack(dots.system) == before);
    dots.Rewire({.settings = settings}); // the wire taken out
    CHECK(ReadBack(dots.system) == before);
}

TEST_CASE("particle push: on a lane, a field wired in while they play moves the ones there are",
          "[gl][particles]")
{
    REQUIRE_GL();
    test::Patch patch;
    patch.Add(model::NodeType::Viewport);
    ParticlesParams settings = BoxOfDots(0.f, 0);
    settings.y = 1.f; // where a new Camera looks
    settings.startSize = settings.endSize = 1.f;
    settings.fadeIn = settings.fadeOut = 0.f;
    settings.flow = 10.f;
    const std::string dots = patch.Add(model::NodeType::Particles);
    patch.graph.Find(dots)->params = settings;
    const std::string camera = patch.Add(model::NodeType::Camera, {dots});
    REQUIRE(model::Connect(patch.graph, camera, "viewport", 0));

    test::TestLane lane;
    const auto plan = [&] {
        return engine::LanePlanOf(engine::CompileProgram(patch.graph), "scene");
    };
    REQUIRE(lane.Prepare(1, "", plan()).ok);
    lane.CentreOf(1, 100.0);
    const int still = lane.CentreOf(1, 101.0)[0];

    REQUIRE(model::Connect(patch.graph, patch.Position(model::Axis::X), dots, model::kPushInput));
    lane.lane->SetPlan(1, plan());
    for (int tenth = 1; tenth < 40; ++tenth)
        lane.CentreOf(1, 101.0 + 0.1 * tenth);

    CHECK(lane.CentreOf(1, 105.0)[0] < still); // only the newest are still near their start
    CHECK(lane.lane->ParticlesAlive(dots) == 50);
}

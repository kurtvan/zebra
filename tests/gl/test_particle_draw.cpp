// A Camera drawing Particles nodes (scene3d/ParticlesPass): glowing dots that add up, hidden
// behind solid objects, moved once a frame however many Cameras see them.

#include "engine/VideoChain.hpp"
#include "gl/GlTestContext.hpp"
#include "gl/TestLane.hpp"
#include "scene3d/CameraRenderer.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/ParticlesPass.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>
#include <utility>
#include <vector>

using namespace gv;
using Catch::Approx;
using model::ParticlesParams;
using scene3d::Vec3;

namespace {

constexpr int kSize = 64;

/// A picture to draw into, and its pixels from 0 to 1.
struct Picture {
    Picture()
    {
        texture = test::Texture(kSize, kSize, {});
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    ~Picture()
    {
        glDeleteFramebuffers(1, &fbo);
        glDeleteTextures(1, &texture);
    }
    [[nodiscard]] auto Pixels() const -> std::vector<std::uint8_t>
    {
        std::vector<std::uint8_t> pixels(size_t{kSize} * kSize * 4);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glReadPixels(0, 0, kSize, kSize, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return pixels;
    }
    [[nodiscard]] auto Middle() const -> Vec3
    {
        const auto pixels = Pixels();
        const size_t at = (size_t{kSize / 2} * kSize + kSize / 2) * 4;
        return {pixels[at] / 255.f, pixels[at + 1] / 255.f, pixels[at + 2] / 255.f};
    }
    /// The red of every pixel, summed: how much light there is.
    [[nodiscard]] auto Light() const -> float
    {
        const auto pixels = Pixels();
        float light = 0.f;
        for (size_t at = 0; at < pixels.size(); at += 4)
            light += pixels[at] / 255.f;
        return light;
    }
    GLuint texture{0}, fbo{0};
};

/// `count` still dots at one place after a second (Shown), full colour all their lives.
auto Dots(float count, float size, Vec3 colour) -> ParticlesParams
{
    ParticlesParams dots;
    dots.shape = model::EmitShape::Point;
    dots.flow = count;
    dots.speed = 0.f;
    dots.life = 60.f;
    dots.turbulence = 0.f;
    dots.startSize = dots.endSize = size;
    dots.startRed = dots.endRed = colour[0];
    dots.startGreen = dots.endGreen = colour[1];
    dots.startBlue = dots.endBlue = colour[2];
    dots.fadeIn = dots.fadeOut = 0.f;
    return dots;
}

/// A camera 5 back from the origin, looking at it, over black, seeing `particles`.
auto Looking(const ParticlesParams& particles) -> scene3d::Scene
{
    scene3d::Scene scene;
    scene.camera.position = {0.f, 0.f, 5.f};
    scene.lights.push_back({.direction = {0.f, 0.f, 1.f}});
    scene.objects.push_back({.nodeId = "particles-1", .particles = particles});
    scene.particles.push_back({.nodeId = "particles-1", .settings = particles});
    return scene;
}

auto GreenBoxAt(float z) -> scene3d::DrawnObject
{
    scene3d::DrawnObject box{.kind = model::NodeType::Box, .nodeId = "box-1"};
    box.params = {{"sizeX", 1.f}, {"sizeY", 1.f}, {"sizeZ", 1.f}};
    box.transform[14] = z;
    box.material.colour = {0.f, 0.8f, 0.f};
    return box;
}

/// `scene` drawn by a Camera step a second after it starts.
struct Shown {
    explicit Shown(const scene3d::Scene& scene)
    {
        const std::vector<engine::VideoStep> steps{
            {.camera = engine::CameraStep{"camera-1", {}, scene, 1}}};
        chain.RunSteps(0, steps, {}, buffers, {.timeDelta = 1.f}, {picture.texture, picture.fbo},
                       {}, kSize, kSize);
        CHECK(glGetError() == GL_NO_ERROR);
    }
    Picture picture;
    engine::VideoChain chain;
    engine::IsfNodeBuffers buffers;
};

} // namespace

TEST_CASE("particle draw: a dot glows in the middle, soft at its edge, nothing around it",
          "[gl][particles]")
{
    REQUIRE_GL();
    const Shown shown(Looking(Dots(1.f, 1.f, {1.f, 0.5f, 0.f})));
    const Vec3 middle = shown.picture.Middle();
    CHECK(middle[0] == Approx(1.f - std::exp(-1.f)).margin(0.02));
    CHECK(middle[1] == Approx(1.f - std::exp(-0.5f)).margin(0.02));
    CHECK(middle[2] == 0.f);

    const auto pixels = shown.picture.Pixels();
    CHECK(pixels[0] == 0);
    CHECK(pixels[3] == 255); // still opaque
    const auto partly = std::count_if(pixels.begin(), pixels.end(),
                                      [](std::uint8_t value) { return value > 5 && value < 80; });
    CHECK(partly > 10);
}

TEST_CASE("particle draw: dots add up, and reach white gently", "[gl][particles]")
{
    REQUIRE_GL();
    const Vec3 dim{0.2f, 0.1f, 0.02f};
    Vec3 before{};
    for (const float count : {1.f, 2.f, 4.f, 8.f, 16.f})
    {
        INFO(count);
        const Vec3 middle = Shown(Looking(Dots(count, 1.f, dim))).picture.Middle();
        for (size_t channel = 0; channel < 3; ++channel)
        {
            CHECK(middle[channel] > before[channel]);
            CHECK(middle[channel] == Approx(1.f - std::exp(-count * dim[channel])).margin(0.02));
        }
        before = middle;
    }

    // Even deep red dots, and even over a white background, end up white and not past it.
    const Vec3 crowd = Shown(Looking(Dots(500.f, 1.f, dim))).picture.Middle();
    CHECK(*std::ranges::min_element(crowd) > 0.99f);

    scene3d::Scene bright = Looking(Dots(8.f, 1.f, dim));
    bright.camera.background = {1.f, 1.f, 1.f};
    CHECK(Shown(bright).picture.Middle() == Vec3{1.f, 1.f, 1.f});
}

TEST_CASE("particle draw: a box hides the dots behind it, not those in front", "[gl][particles]")
{
    REQUIRE_GL();
    scene3d::Scene scene = Looking(Dots(4.f, 0.5f, {1.f, 0.f, 0.f}));
    scene.objects.push_back(GreenBoxAt(2.f)); // between the camera and the dots
    const Vec3 hidden = Shown(scene).picture.Middle();
    CHECK(hidden[0] == 0.f);
    CHECK(hidden[1] > 0.5f);

    scene.objects.back() = GreenBoxAt(-2.f);
    const Vec3 inFront = Shown(scene).picture.Middle();
    CHECK(inFront[0] > 0.9f);
    CHECK(inFront[1] > 0.5f); // the box's light and the dots' together
}

TEST_CASE("particle draw: a dot smaller than a pixel gets dimmer, wherever it falls",
          "[gl][particles]")
{
    REQUIRE_GL();
    // At 64 pixels, 5 away, a pixel is about 0.09 across. A half-size dot gives a quarter of the
    // light.
    const auto lightOf = [](float size, float x) {
        ParticlesParams dots = Dots(1.f, size, {0.5f, 0.f, 0.f});
        dots.x = x;
        return Shown(Looking(dots)).picture.Light();
    };
    const float whole = lightOf(0.09f, 0.f);
    CHECK(whole > 0.1f);
    CHECK(lightOf(0.045f, 0.f) == Approx(whole / 4.f).margin(whole * 0.08f));
    for (const float x : {0.02f, 0.045f, 0.07f})
        CHECK(lightOf(0.09f, x) == Approx(whole).margin(whole * 0.35f));
}

TEST_CASE("particle draw: size, colour and fades follow each dot's life", "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams dots = Dots(1.f, 1.f, {1.f, 0.f, 0.f});
    dots.endRed = 0.f;
    dots.endBlue = 1.f;
    dots.lifeVariation = 0.f;
    scene3d::ParticleSystems systems;
    scene3d::CameraRenderer camera;
    Picture picture;
    camera.DrawParticlesFrom(&systems);

    // One starts at 1 s and lives 4 s; seen as it starts, halfway and nearly dead.
    dots.life = 4.f;
    const auto seenAfter = [&](double seconds) {
        systems["particles-1"].Advance({.settings = dots}, seconds, -1);
        dots.flow = 0.f; // just the one
        camera.Draw(Looking(dots), 0.f, -1, picture.fbo, kSize, kSize);
        return picture.Middle();
    };
    const Vec3 young = seenAfter(1.0);
    CHECK(young[0] > 0.6f);
    CHECK(young[2] < 0.01f);
    const Vec3 middleAged = seenAfter(2.0);
    CHECK(middleAged[0] == Approx(middleAged[2]).margin(0.02));
    dots.fadeOut = 0.5f;
    CHECK(seenAfter(1.0)[2] == Approx(1.f - std::exp(-0.75f * 0.5f)).margin(0.02));
    dots.fadeOut = 0.f;
    dots.endSize = 0.f;
    const float shrunk = (seenAfter(0.0), picture.Light());
    dots.endSize = 1.f;
    CHECK(shrunk < (seenAfter(0.0), picture.Light()) * 0.2f);
    CHECK(seenAfter(1.01) == Vec3{}); // dead
}

TEST_CASE("particle draw: a Transform moves, turns and grows the dots", "[gl][particles]")
{
    REQUIRE_GL();
    ParticlesParams dots = Dots(10.f, 0.5f, {0.1f, 0.1f, 0.1f});
    dots.x = 0.5f;
    scene3d::Scene placed = Looking(dots);
    placed.objects[0].transform =
        scene3d::TransformMatrix({.moveX = -0.5f, .rotateZ = 90.f, .scale = 2.f});

    // Twice as far out and as big, a quarter turn up, then to the left.
    dots.x = -0.5f;
    dots.y = 1.f;
    dots.startSize = dots.endSize = 1.f;
    const Shown through(placed);
    const Shown direct(Looking(dots));

    const auto got = through.picture.Pixels();
    const auto expected = direct.picture.Pixels();
    int furthest = 0;
    for (size_t at = 0; at < got.size(); ++at)
        furthest = std::max(furthest, std::abs(got[at] - expected[at]));

    CHECK(furthest <= 2);
    CHECK(direct.picture.Light() > 10.f);
}

TEST_CASE("particle draw: dots seen in two places are one set, moved once a frame",
          "[gl][particles]")
{
    REQUIRE_GL();
    scene3d::Scene scene = Looking(Dots(10.f, 0.5f, {0.1f, 0.1f, 0.1f}));
    Picture once, twice;
    engine::VideoChain chain;
    engine::IsfNodeBuffers alone, shared;

    const auto draw = [&](Picture& picture, engine::IsfNodeBuffers& buffers) {
        const std::vector<engine::VideoStep> steps{
            {.camera = engine::CameraStep{"camera-1", {}, scene, 1}}};
        chain.RunSteps(0, steps, {}, buffers, {.timeDelta = 1.f, .frame = 1},
                       {picture.texture, picture.fbo}, {}, kSize, kSize);
    };

    draw(once, alone);
    scene.objects.push_back(scene.objects[0]);
    scene.objects[0].transform = scene3d::TransformMatrix({.moveX = -1.f});
    scene.objects[1].transform = scene3d::TransformMatrix({.moveX = 1.f});
    draw(twice, shared);

    CHECK(shared.particles.at("particles-1").Alive() == 10);
    CHECK(twice.Middle()[0] == 0.f);
    CHECK(twice.Light() == Approx(2.f * once.Light()).epsilon(0.1));
}

TEST_CASE("particle draw: two Cameras see the same dots, moved once a frame", "[gl][particles]")
{
    REQUIRE_GL();
    const scene3d::Scene scene = Looking(Dots(10.f, 1.f, {0.5f, 0.5f, 0.5f}));
    Picture first, second;
    engine::VideoChain chain;
    engine::IsfNodeBuffers buffers;

    for (int frame = 0; frame < 3; ++frame)
    {
        const isf::IsfClock clock{.timeDelta = 0.5f, .frame = frame};
        for (const auto& [name, picture] : {std::pair{"camera-1", &first}, {"camera-2", &second}})
        {
            const std::vector<engine::VideoStep> steps{
                {.camera = engine::CameraStep{name, {}, scene, 1}}};
            chain.RunSteps(0, steps, {}, buffers, clock, {picture->texture, picture->fbo}, {},
                           kSize, kSize);
        }
    }

    CHECK(buffers.particles.size() == 1);
    CHECK(buffers.particles.at("particles-1").Alive() == 15);
    CHECK(first.Pixels() == second.Pixels());
    CHECK(first.Middle()[0] > 0.9f);
}

TEST_CASE("particle draw: a lane plays a scene's particles from none, the same every time",
          "[gl][particles]")
{
    REQUIRE_GL();
    model::Graph graph;
    model::AddNode(graph, model::NodeType::Viewport, 0.f, 0.f);
    const std::string camera = model::AddNode(graph, model::NodeType::Camera, 0.f, 0.f);
    const std::string particles = model::AddNode(graph, model::NodeType::Particles, 0.f, 0.f);
    ParticlesParams dots = Dots(10.f, 2.f, {0.1f, 0.1f, 0.1f});
    dots.y = 1.f; // where a new Camera looks
    graph.Find(particles)->params = dots;
    REQUIRE(model::Connect(graph, particles, camera, 0));
    REQUIRE(model::Connect(graph, camera, "viewport", 0));
    const auto plan = engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    test::TestLane lane;

    // Cut to twice, each time as a new instance, as the scene pool does.
    for (const engine::InstanceId instance : {1, 2})
    {
        REQUIRE(lane.Prepare(instance, "", plan).ok);
        const double start = 100.0 * static_cast<double>(instance);
        CHECK(lane.CentreOf(instance, start)[0] == 0);

        const int after1s = lane.CentreOf(instance, start + 1.0)[0]; // 10 dots
        CHECK(after1s == Approx(255.0 * (1.0 - std::exp(-1.0))).margin(4));
        CHECK(lane.CentreOf(instance, start + 2.0)[0] > after1s + 30);
    }
}

TEST_CASE("particle draw: on a lane, through two Transforms into a Join objects", "[gl][particles]")
{
    REQUIRE_GL();
    using model::Connect;
    model::Graph graph;
    const auto add = [&](model::NodeType type) { return model::AddNode(graph, type, 0.f, 0.f); };
    add(model::NodeType::Viewport);
    const std::string camera = add(model::NodeType::Camera);
    const std::string particles = add(model::NodeType::Particles);
    const std::string join = add(model::NodeType::JoinObjects);

    ParticlesParams dots = Dots(10.f, 2.f, {0.1f, 0.1f, 0.1f});
    dots.y = 1.f;
    dots.x = -30.f; // out of sight, unless a Transform brings them back
    graph.Find(particles)->params = dots;

    for (int input = 0; input < 2; ++input)
    {
        const std::string transform = add(model::NodeType::Transform);
        graph.Find(transform)->params = model::TransformParams{.moveX = 30.f};
        REQUIRE(Connect(graph, particles, transform, 0));
        REQUIRE(Connect(graph, transform, join, input));
    }

    REQUIRE(Connect(graph, join, camera, 0));
    REQUIRE(Connect(graph, camera, "viewport", 0));
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", engine::LanePlanOf(engine::CompileProgram(graph), "scene")).ok);

    // 10 dots, seen in two places that are the same one: twice the light, but not twice as many.
    lane.CentreOf(1, 100.0);
    CHECK(lane.CentreOf(1, 101.0)[0] == Approx(255.0 * (1.0 - std::exp(-2.0))).margin(4));
}

namespace {

/// A scene whose Beat bursts 100 dots off a sphere, drawn by a lane from signals the test gives.
struct BurstingLane {
    BurstingLane()
    {
        model::Graph graph;
        model::AddNode(graph, model::NodeType::Viewport, 0.f, 0.f);
        const std::string camera = model::AddNode(graph, model::NodeType::Camera, 0.f, 0.f);
        const std::string sphere = model::AddNode(graph, model::NodeType::Sphere, 0.f, 0.f);
        const std::string particles = model::AddNode(graph, model::NodeType::Particles, 0.f, 0.f);
        const std::string beat = model::AddNode(graph, model::NodeType::Beat, 0.f, 0.f);

        model::Node& node = *graph.Find(particles);
        node.params =
            ParticlesParams{.flow = 0.f, .burstSize = 100.f, .life = 60.f, .lifeVariation = 0.f};
        const int burst = model::ParamInput(node, model::ParamIndex(node, "burst"));
        REQUIRE(model::Connect(graph, sphere, particles, model::kEmitFromInput));
        REQUIRE(model::Connect(graph, beat, particles, burst));
        REQUIRE(model::Connect(graph, particles, camera, 0));
        REQUIRE(model::Connect(graph, camera, "viewport", 0));
        plan = engine::LanePlanOf(engine::CompileProgram(graph), "scene");
    }

    /// Hands the lane the next tick, with the beat's pulse at `pulse`.
    void Tick(float pulse)
    {
        ++tick;
        lane.lane->Tick({}, tick, {}, {{"beat-1", pulse}}, 0.02 * static_cast<double>(tick));
    }

    /// The dots alive once the lane has drawn the newest tick.
    auto AliveOnceDrawn() -> int
    {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(20);
        REQUIRE(lane.lane->WaitForTick(tick, until));
        return lane.lane->ParticlesAlive("particles-1").value_or(-1);
    }

    auto AliveAfter(float pulse) -> int
    {
        Tick(pulse);
        return AliveOnceDrawn();
    }

    engine::LanePlan plan;
    test::TestLane lane;
    long long tick{0};
};

} // namespace

TEST_CASE("particle draw: a lane bursts once each time the signal turns on, from a scene's start",
          "[gl][particles]")
{
    REQUIRE_GL();
    BurstingLane show;
    REQUIRE(show.lane.Prepare(1, "", show.plan).ok);
    show.lane.lane->SetLive(1);
    CHECK(show.AliveAfter(1.f) == 100); // already on as the scene starts, as an ISF event fires
    CHECK(show.AliveAfter(1.f) == 100);
    CHECK(show.AliveAfter(0.f) == 100);
    CHECK(show.AliveAfter(0.9f) == 200);

    // The next scene has a Beat of the same name: what this one's did makes no difference to it.
    REQUIRE(show.lane.Prepare(2, "", show.plan).ok);
    show.lane.lane->SetLive(2);
    CHECK(show.AliveAfter(1.f) == 100);
}

TEST_CASE("particle draw: frames the lane misses neither lose a burst nor repeat one",
          "[gl][particles]")
{
    REQUIRE_GL();
    BurstingLane show;
    REQUIRE(show.lane.Prepare(1, "", show.plan).ok);
    show.lane.lane->SetLive(1);
    CHECK(show.AliveAfter(0.f) == 0);

    // Two pulses come and go while the lane is busy with one frame.
    show.lane.lane->SetTickDelayForTests(300);
    show.Tick(0.f);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    for (const float pulse : {1.f, 0.f, 1.f, 1.f, 0.f})
        show.Tick(pulse);
    show.lane.lane->SetTickDelayForTests(0);

    CHECK(show.AliveOnceDrawn() == 200);
    CHECK(show.AliveAfter(0.f) == 200);
}

TEST_CASE("particle draw: a cut on a busy lane keeps the new scene's burst, not the old one's",
          "[gl][particles]")
{
    REQUIRE_GL();
    BurstingLane show;
    REQUIRE(show.lane.Prepare(1, "", show.plan).ok);
    REQUIRE(show.lane.Prepare(2, "", show.plan).ok);
    show.lane.lane->SetLive(1);
    CHECK(show.AliveAfter(0.f) == 0);

    show.lane.lane->SetTickDelayForTests(300);
    show.Tick(0.f);
    std::this_thread::sleep_for(std::chrono::milliseconds(100));
    show.Tick(1.f); // a pulse the first scene never gets to draw
    show.lane.lane->SetLive(2);
    for (const float pulse : {0.f, 1.f, 0.f})
        show.Tick(pulse);
    show.lane.lane->SetTickDelayForTests(0);

    CHECK(show.AliveOnceDrawn() == 100);
}

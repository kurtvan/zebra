// The previews of Particles nodes: copies of the live show's own dots (engine/ParticleCopies),
// which change nothing in the show, drawn by the previews' painter.

#include "engine/PictureSources.hpp"
#include "gl/ParticleRun.hpp"
#include "gl/TestLane.hpp"
#include "nodes/NodeTestKit.hpp"
#include "thumbnails/ObjectPreviewPainter.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <iterator>
#include <thread>
#include <vector>

using namespace gv;
using model::NodeType;
using Pixel = std::array<std::uint8_t, 4>;
using Pixels = std::vector<Pixel>;

namespace {

constexpr const char* kScene = "scene";
constexpr int kTicks = 20; //!< 0.05 s apart.

/// Particles -> Transform -> Camera -> viewport.
struct ParticlesPatch {
    ParticlesPatch()
    {
        model::Graph& graph = scene.Graph();
        model::Connect(graph, particles, transform, 0);
        model::Connect(graph, transform, camera, 0);
        model::Connect(graph, camera, "viewport", 0);
        model::FollowWires(graph);
    }

    test::NodeScene scene;
    std::string particles{scene.Add(NodeType::Particles)};
    std::string transform{scene.Add(NodeType::Transform)};
    std::string camera{scene.Add(NodeType::Camera)};
};

/// Every pixel of a whole RGBA8 texture.
auto PixelsOf(GLuint texture) -> Pixels
{
    GLint width = 0;
    GLint height = 0;
    glBindTexture(GL_TEXTURE_2D, texture);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &width);
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_HEIGHT, &height);
    Pixels pixels(static_cast<size_t>(width) * static_cast<size_t>(height));
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return pixels;
}

/// `node`'s preview in `patch`, with `dots`.
auto DrawPreview(thumbnails::ObjectPreviewPainter& painter,
                 const ParticlesPatch& patch,
                 const std::string& node,
                 const scene3d::DotsByNode& dots) -> Pixels
{
    const auto part =
        thumbnails::PartForObjectPreview(patch.scene.performance.scenes[0].graph, node);
    auto scene = thumbnails::SceneForObjectPreview(part, {}, nullptr, dots);
    REQUIRE(scene);

    const GLuint texture =
        test::Texture(thumbnails::kObjectPreviewWidth, thumbnails::kObjectPreviewHeight, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    CHECK(painter.Draw({.key = node, .scene = std::move(*scene), .dots = dots}, fbo, 0.0) == "");

    const Pixels pixels = PixelsOf(texture);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return pixels;
}

/// The share of `pixels` that glow orange, as the dots do by default.
auto Glowing(const Pixels& pixels) -> float
{
    const auto isDot = [](const Pixel& pixel) { return pixel[0] > pixel[2] + 20; };
    return static_cast<float>(std::ranges::count_if(pixels, isDot)) /
           static_cast<float>(pixels.size());
}

/// A second of `patch`, played from its start by a lane of its own.
struct Played {
    std::vector<Pixels> frames;
    int alive{0};
    int copies{0};      //!< Of its dots, taken while it played.
    float glowing{0.f}; //!< In the last preview drawn of them.
};

auto Play(const ParticlesPatch& patch, bool hasPreviews) -> Played
{
    test::TestLane lane;
    const auto program = engine::CompileProgram(patch.scene.performance.scenes[0].graph);
    REQUIRE(lane.Prepare(1, "", engine::LanePlanOf(program, kScene)).ok);
    lane.lane->SetLive(1);

    Played played;
    thumbnails::ObjectPreviewPainter painter;
    engine::ParticleCopies& copies = lane.pictures->Dots();
    scene3d::DotsCopy last;
    for (int tick = 0; tick < kTicks; ++tick)
    {
        if (hasPreviews)
            copies.Ask(kScene, {patch.particles});

        const engine::PublishedFrame frame = lane.FrameOfTick(tick, 100.0 + tick * 0.05);
        glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
        glDeleteSync(frame.fence);
        played.frames.push_back(PixelsOf(frame.texture));

        copies.TakeFinished();
        const scene3d::DotsCopy copy = copies.Get(kScene, patch.particles);
        const bool isNew = copy != nullptr && copy != last && copy->count > 0;
        if (!isNew)
            continue;

        last = copy;
        ++played.copies;
        played.glowing =
            Glowing(DrawPreview(painter, patch, patch.particles, {{patch.particles, copy}}));
    }

    played.alive = lane.lane->ParticlesAlive(patch.particles).value_or(-1);
    return played;
}

/// Dots that flew for a while.
void Fly(scene3d::ParticleSystem& system, int steps)
{
    const scene3d::ParticleStream stream{
        .nodeId = "particles",
        .settings = {.flow = 2000.f, .mostAtOnce = 1000.f, .life = 1.f}};
    for (int step = 0; step < steps; ++step)
        system.Advance(stream, 0.05, -1);
}

} // namespace

TEST_CASE("particle previews: copying and drawing the dots leaves the show as it is, bit for bit",
          "[gl][previews][particles]")
{
    REQUIRE_GL();
    const ParticlesPatch patch;
    const Played without = Play(patch, false);
    const Played with = Play(patch, true);

    CHECK(without.copies == 0);
    CHECK(with.copies > 3); // they were copied, and drawn
    CHECK(with.glowing > 0.02f);

    CHECK(with.alive == without.alive);
    CHECK(with.alive > 300);
    REQUIRE(with.frames.size() == without.frames.size());
    for (size_t frame = 0; frame < with.frames.size(); ++frame)
    {
        CAPTURE(frame);
        const bool isSame = with.frames[frame] == without.frames[frame]; // CHECK would print all
        CHECK(isSame);
    }
    const bool hasDots = Glowing(with.frames.back()) > 0.f;
    CHECK(hasDots);
}

TEST_CASE("particle previews: a copy holds the dots of its moment, until nobody has it",
          "[gl][previews][particles]")
{
    REQUIRE_GL();
    scene3d::ParticleSystem system;
    const auto runs = [&] { return std::ranges::distance(system.Runs()); };
    for (int step = 0; step < 1000 && runs() < 2; ++step)
        Fly(system, 1);
    REQUIRE(runs() == 2); // its slots have gone round: the newest are before the oldest

    engine::ParticleCopies copies;
    scene3d::DotsCopy copy = copies.Copy(system);
    std::vector<scene3d::Particle> alive = test::ReadBack(system);
    std::erase_if(alive, [](const auto& dot) { return dot.age >= dot.life; });
    REQUIRE(alive.size() > 500);

    Fly(system, 3);
    const scene3d::DotsCopy later = copies.Copy(system);
    CHECK(later->buffer != copy->buffer);
    const bool isAsItWas = scene3d::ReadSomeDots(*copy, 1 << 20) == alive;
    CHECK(isAsItWas);

    // Some of them: no more than asked for, and from all over.
    const auto some = scene3d::ReadSomeDots(*copy, 512);
    CHECK(some.size() <= 512);
    CHECK(some.front() == alive.front());
    CHECK(some.back().age < alive[alive.size() / 2].age); // the oldest come first

    const GLuint buffer = copy->buffer;
    copy.reset();
    CHECK(copies.Copy(system)->buffer == buffer); // used again
}

TEST_CASE("particle previews: a node that no Camera sees any more has no dots",
          "[gl][previews][particles]")
{
    REQUIRE_GL();
    ParticlesPatch patch;
    test::TestLane lane;
    engine::ParticleCopies& copies = lane.pictures->Dots();
    const auto prepare = [&](engine::InstanceId instance) {
        const auto program = engine::CompileProgram(patch.scene.Graph());
        REQUIRE(lane.Prepare(instance, "", engine::LanePlanOf(program, kScene)).ok);
    };
    /// Asks, plays, and takes in what's finished until it is as expected, or a second's gone by.
    const auto hasDotsAfterPlaying = [&](engine::InstanceId instance, bool isExpected) {
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(1);
        bool hasDots = !isExpected;
        while (hasDots != isExpected && std::chrono::steady_clock::now() < until)
        {
            copies.Ask(kScene, {patch.particles});
            glDeleteSync(lane.LastFrame(instance).fence);
            copies.TakeFinished();
            hasDots = copies.Get(kScene, patch.particles) != nullptr;
        }
        return hasDots;
    };

    prepare(1);
    CHECK(hasDotsAfterPlaying(1, true));

    model::Disconnect(patch.scene.Graph(), patch.transform, 0);
    prepare(2);
    CHECK_FALSE(hasDotsAfterPlaying(2, false));
}

TEST_CASE("particle previews: only what's asked for of this scene and show is had",
          "[gl][previews][particles]")
{
    REQUIRE_GL();
    scene3d::ParticleSystem system;
    Fly(system, 4);
    engine::ParticleCopies copies;
    const auto publish = [&](const std::string& scene, std::uint64_t show) {
        GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
        copies.Publish(scene, show, {{"particles", copies.Copy(system)}}, fence);
        glFinish();
        const auto until = std::chrono::steady_clock::now() + std::chrono::milliseconds(500);
        while (copies.Get(scene, "particles") == nullptr &&
               std::chrono::steady_clock::now() < until)
        {
            copies.TakeFinished();
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
        }
    };

    copies.Ask(kScene, {"particles"});
    CHECK(copies.TakeAsks("another").nodes.empty());
    const auto asked = copies.TakeAsks(kScene);
    CHECK(asked.nodes == std::set<std::string>{"particles"});
    CHECK(copies.TakeAsks(kScene).nodes.empty()); // answered

    publish(kScene, asked.show);
    CHECK(copies.Get(kScene, "particles") != nullptr);
    CHECK(copies.Get("another", "particles") == nullptr);

    copies.StartNewShow();
    CHECK(copies.Get(kScene, "particles") == nullptr);
    publish(kScene, asked.show); // drawn before the new show opened
    CHECK(copies.Get(kScene, "particles") == nullptr);
    copies.DeleteBuffers();
}

TEST_CASE("particle previews: a node after them shows them too, and both hold still in the frame",
          "[gl][previews][particles]")
{
    REQUIRE_GL();
    ParticlesPatch patch;
    model::ParamsOf<model::TransformParams>(patch.scene.Node(patch.transform)).scale = 20.f;
    scene3d::ParticleSystem system;
    Fly(system, 30);
    engine::ParticleCopies copies;
    const scene3d::DotsByNode dots{{patch.particles, copies.Copy(system)}};

    // The framing makes up for the size a Transform gives them.
    thumbnails::ObjectPreviewPainter painter;
    const float own = Glowing(DrawPreview(painter, patch, patch.particles, dots));
    const float scaled = Glowing(DrawPreview(painter, patch, patch.transform, dots));
    CHECK(own > 0.02f);
    CHECK(scaled > own * 0.8f);
    CHECK(scaled < own * 1.25f);
}

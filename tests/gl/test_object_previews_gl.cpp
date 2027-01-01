// The previews of 3D object nodes, really drawn: each shows its object, and ten of them fit the
// time that previews may take.

#include "app/NodePreviews.hpp"
#include "gl/GlTestContext.hpp"
#include "gl/GpuYardstick.hpp"
#include "nodes/NodeTestKit.hpp"
#include "thumbnails/ObjectPreviewPainter.hpp"
#include "thumbnails/PreviewRenderer.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <thread>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

using Pixel = std::array<std::uint8_t, 4>;
constexpr int kWide = thumbnails::kObjectPreviewWidth;
constexpr int kTall = thumbnails::kObjectPreviewHeight;

/// A preview read back, its bottom row first.
struct Picture {
    std::vector<Pixel> pixels = std::vector<Pixel>(static_cast<size_t>(kWide) * kTall);

    auto At(int x, int y) const -> const Pixel&
    {
        return pixels[static_cast<size_t>(y) * kWide + static_cast<size_t>(x)];
    }
    auto Middle() const -> const Pixel&
    {
        return At(kWide / 2, kTall / 2);
    }
    /// The share of it that isn't background, whose colour its top left corner has.
    auto Covered() const -> float
    {
        const Pixel& behind = At(0, kTall - 1);
        const auto isObject = [&](const Pixel& pixel) {
            return std::abs(pixel[0] - behind[0]) > 4 || std::abs(pixel[1] - behind[1]) > 4;
        };
        return static_cast<float>(std::ranges::count_if(pixels, isObject)) /
               static_cast<float>(pixels.size());
    }
};

auto JobFor(const model::Graph& graph, const std::string& node) -> thumbnails::ObjectPreviewJob
{
    auto scene = thumbnails::SceneForObjectPreview(thumbnails::PartForObjectPreview(graph, node),
                                                   {}, nullptr);
    REQUIRE(scene);
    return {.key = node, .scene = std::move(*scene)};
}

auto Draw(thumbnails::ObjectPreviewPainter& painter,
          const model::Graph& graph,
          const std::string& node,
          const scene3d::PictureTextures& pictures = {}) -> Picture
{
    const GLuint texture = test::Texture(kWide, kTall, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    thumbnails::ObjectPreviewJob job = JobFor(graph, node);
    job.pictures = pictures;
    const std::string error = painter.Draw(job, fbo, 0.0);
    CHECK(error == "");

    Picture picture;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kWide, kTall, GL_RGBA, GL_UNSIGNED_BYTE, picture.pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return picture;
}

/// The picture a preview shows, which has to be the size of an object's.
auto ReadBack(GLuint texture) -> Picture
{
    REQUIRE(texture != 0);
    glBindTexture(GL_TEXTURE_2D, texture);
    GLint wide = 0;
    glGetTexLevelParameteriv(GL_TEXTURE_2D, 0, GL_TEXTURE_WIDTH, &wide);
    REQUIRE(wide == kWide);

    Picture picture;
    glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, picture.pixels.data());
    glBindTexture(GL_TEXTURE_2D, 0);
    return picture;
}

/// Plans frames, 0.1 s apart, until every preview of `scene` has a picture.
struct Canvas {
    thumbnails::PreviewRenderer renderer;
    app::NodePreviews previews;
    double now{0.0};

    Canvas()
    {
        REQUIRE(renderer.Start());
    }
    ~Canvas()
    {
        renderer.Stop();
    }
    void Plan(const model::Graph& graph)
    {
        now += 0.1;
        previews.Plan({.renderer = &renderer, .graph = &graph, .sceneId = "scene", .now = now});
        std::this_thread::sleep_for(std::chrono::milliseconds(20));
    }
};

/// A scene with ten nodes that show an object.
struct TenObjects {
    test::NodeScene scene;
    std::vector<std::string> nodes;

    TenObjects()
    {
        for (const NodeType type :
             {NodeType::Material, NodeType::Box, NodeType::Sphere, NodeType::Plane, NodeType::Torus,
              NodeType::Light, NodeType::Box, NodeType::Torus, NodeType::Sphere,
              NodeType::JoinObjects})
            nodes.push_back(scene.Add(type));

        model::Connect(scene.Graph(), nodes[2], nodes.back(), 0);
        model::FollowWires(scene.Graph());
    }
};

} // namespace

TEST_CASE("object previews: every type of 3D object shows something", "[gl][previews]")
{
    REQUIRE_GL();
    thumbnails::ObjectPreviewPainter painter;
    for (const model::NodeDef& def : model::NodeDefs())
    {
        test::NodeScene scene;
        const std::string node = def.type != NodeType::Viewport ? scene.Add(def.type) : "";
        const bool isLiveOnly = def.type == NodeType::Particles; // test_particle_previews_gl
        if (node.empty() || isLiveOnly || !thumbnails::HasObjectPreview(scene.Node(node)))
            continue;

        const bool isGround = def.type == NodeType::FieldGround;
        const bool isShape = def.type == NodeType::FieldShape;
        const NodeType input = isGround  ? NodeType::Noise
                               : isShape ? NodeType::FieldDistance
                                         : NodeType::Box;
        const bool takesOne = def.inputCount != nullptr && def.inputCount(scene.Node(node)) > 0;
        if (takesOne)
            model::Connect(scene.Graph(), scene.Add(input), node, 0);
        model::FollowWires(scene.Graph());

        CAPTURE(def.jsonName);
        const Picture picture = Draw(painter, scene.Graph(), node);
        CHECK(picture.Covered() > 0.05f);
        CHECK(picture.Middle()[3] == 255);
        if (def.type != NodeType::Torus) // which has a hole there
            CHECK(picture.Middle()[0] > 40);
        if (!isGround) // it goes on for ever
            CHECK(picture.Covered() < 0.6f);
    }
}

TEST_CASE("object previews: a red Material is red, and a blue light's sphere blue",
          "[gl][previews]")
{
    REQUIRE_GL();
    thumbnails::ObjectPreviewPainter painter;
    test::NodeScene scene;
    const std::string material = scene.Add(NodeType::Material, [](model::Node& node) {
        auto& params = model::ParamsOf<model::MaterialParams>(node);
        params.red = 1.f, params.green = 0.f, params.blue = 0.f;
    });
    const Pixel red = Draw(painter, scene.Graph(), material).Middle();
    CHECK(red[0] > 150);
    CHECK(red[1] == 0);
    CHECK(red[2] == 0);

    for (const auto kind : {model::LightKind::Sun, model::LightKind::Point})
    {
        const std::string light = scene.Add(NodeType::Light, [&](model::Node& node) {
            auto& params = model::ParamsOf<model::LightParams>(node);
            params.kind = kind;
            params.red = params.green = 0.f;
        });
        const Pixel blue = Draw(painter, scene.Graph(), light).Middle();
        CHECK(blue[2] > 100);
        CHECK(blue[2] > blue[0] + 60); // but for the ambient light, which is white
    }
}

TEST_CASE("object previews: a Material shows its picture, the right way up", "[gl][previews]")
{
    REQUIRE_GL();
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string material = scene.Add(NodeType::Material);
    REQUIRE(model::Connect(scene.Graph(), preset, material, 1));
    model::FollowWires(scene.Graph());

    // Red, with its lower half blue. Without mipmaps, as the live show's copies are.
    std::vector<std::uint8_t> pixels;
    for (int y = 0; y < kTall; ++y)
    {
        const bool isLower = y < kTall / 2;
        for (int x = 0; x < kWide; ++x)
            pixels.insert(pixels.end(), {static_cast<std::uint8_t>(isLower ? 0 : 255), 0,
                                         static_cast<std::uint8_t>(isLower ? 255 : 0), 255});
    }
    const GLuint picture = test::Texture(kWide, kTall, pixels);

    thumbnails::ObjectPreviewPainter painter;
    const Pixel plain = Draw(painter, scene.Graph(), material).Middle();
    CHECK(std::abs(plain[0] - plain[2]) < 60); // grey, until there's a picture

    const Picture shown = Draw(painter, scene.Graph(), material, {{preset, picture}});
    // Seen from a little above, its equator is about a quarter of the way up.
    const Pixel& above = shown.At(kWide / 2, kTall / 3);
    const Pixel& below = shown.At(kWide / 2, kTall / 6);
    CHECK(above[0] > above[2] + 60);
    CHECK(below[2] > below[0] + 60);

    // Another scene's without one, next: it doesn't keep the last.
    const Pixel plainAgain = Draw(painter, scene.Graph(), material).Middle();
    CHECK(plainAgain == plain);
    glDeleteTextures(1, &picture);
}

TEST_CASE("object previews: a Camera draws the same box, only from elsewhere", "[gl][previews]")
{
    REQUIRE_GL();
    thumbnails::ObjectPreviewPainter painter;
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::Box);
    const auto part = thumbnails::PartForObjectPreview(scene.Graph(), box);
    const auto framed =
        thumbnails::FramedScene({.scene = *thumbnails::SceneForObjectPreview(part, {}, nullptr)});

    // At its own size, not twice that and brought down: only edges may differ.
    const GLuint texture = test::Texture(kWide, kTall, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    scene3d::CameraRenderer camera;
    camera.Draw(framed, 0.f, -1, fbo, kWide, kTall);
    Picture byCamera;
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, kWide, kTall, GL_RGBA, GL_UNSIGNED_BYTE, byCamera.pixels.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);

    const Picture shown = Draw(painter, scene.Graph(), box);
    int apart = 0;
    for (size_t i = 0; i < shown.pixels.size(); ++i)
        apart += std::abs(shown.pixels[i][0] - byCamera.pixels[i][0]) > 2 ? 1 : 0;
    CHECK(apart < kWide * kTall / 50);
    CHECK(apart > 100); // its edges are smooth
}

TEST_CASE("object previews: ten of them are drawn, and what each costs is known", "[gl][previews]")
{
    REQUIRE_GL();
    TenObjects ten;
    Canvas canvas;
    for (int frame = 0; frame < 20; ++frame)
        canvas.Plan(ten.scene.Graph());

    for (const std::string& node : ten.nodes)
    {
        CAPTURE(node);
        const Picture shown = ReadBack(canvas.previews.PictureOf(node).texture);
        CHECK(shown.Covered() > 0.01f);
        CHECK(shown.At(kWide - 1, 0)[3] == 255); // all of it's drawn
        CHECK(canvas.previews.CostOf(node));
    }
}

TEST_CASE("object previews: ten stills fit the budget", "[gl][previews]")
{
    REQUIRE_GL();
    TenObjects ten;
    thumbnails::ObjectPreviewPainter painter;
    const GLuint texture = test::Texture(kWide, kTall, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const auto drawAll = [&] {
        for (const std::string& node : ten.nodes)
            CHECK(painter.Draw(JobFor(ten.scene.Graph(), node), fbo, 0.0) == "");
    };

    // By turns, so both have the chip as it is at that moment.
    const test::GpuYardstick yardstick;
    std::vector<double> previews, yardsticks;
    for (int turn = 0; turn < 40; ++turn)
    {
        previews.push_back(test::GpuMillisecondsOf(drawAll));
        yardsticks.push_back(test::GpuMillisecondsOf([&] { yardstick.Draw(); }));
    }
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);

    // They take about 1.7 yardsticks, and up to 2.9 while other programs draw. In milliseconds that's
    // 1 to 5, by how fast the chip runs, so a limit in those fails on one that has slowed down.
    // It's coarse: previews drawn five times over never pass, but three times over they can.
    const double previewsMs = test::MedianOf(previews);
    const double yardstickMs = test::MedianOf(yardsticks);
    CAPTURE(previewsMs, yardstickMs);
    REQUIRE(yardstickMs > 0.0);
    CHECK(previewsMs <= 3.2 * yardstickMs);
}

TEST_CASE("object previews: a Join objects with nothing in it says so", "[gl][previews]")
{
    REQUIRE_GL();
    test::NodeScene scene;
    const std::string join = scene.Add(NodeType::JoinObjects);
    Canvas canvas;
    canvas.Plan(scene.Graph());
    const auto picture = canvas.previews.PictureOf(join);
    CHECK(picture.texture == 0);
    CHECK(std::string(app::DescribeNoPicture(picture)) == "nothing to see");

    model::Connect(scene.Graph(), scene.Add(NodeType::Box), join, 0);
    model::FollowWires(scene.Graph());
    for (int frame = 0; frame < 20 && canvas.previews.PictureOf(join).texture == 0; ++frame)
        canvas.Plan(scene.Graph());
    CHECK(canvas.previews.PictureOf(join).texture != 0);
}

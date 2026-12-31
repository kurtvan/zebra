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
constexpr double kYardstickAtFullSpeedMs = 0.5; //!< On the Mac that kBudgetMs was set on.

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

auto Draw(thumbnails::ObjectPreviewPainter& painter,
          const model::Graph& graph,
          const std::string& node) -> Picture
{
    auto scene = thumbnails::SceneForObjectPreview(thumbnails::PartForObjectPreview(graph, node),
                                                   {}, nullptr);
    REQUIRE(scene);
    const GLuint texture = test::Texture(kWide, kTall, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);

    const std::string error = painter.Draw({.key = node, .scene = std::move(*scene)}, fbo, 0.0);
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

TEST_CASE("object previews: ten stills fit the budget, and each is there", "[gl][previews]")
{
    REQUIRE_GL();
    test::NodeScene scene;
    const std::string material = scene.Add(NodeType::Material);
    for (const NodeType type : {NodeType::Box, NodeType::Sphere, NodeType::Plane, NodeType::Torus,
                                NodeType::Light, NodeType::Box, NodeType::Torus, NodeType::Sphere})
        scene.Add(type);
    const std::string join = scene.Add(NodeType::JoinObjects);
    model::Connect(scene.Graph(), scene.Graph().nodes[2].id, join, 0);
    model::FollowWires(scene.Graph());

    // Ten edits of all ten: what a preview costs is the least it took, as the GPU has others' work
    // in between.
    Canvas canvas;
    test::GpuYardstick yardstick;
    for (int edit = 0; edit < 10; ++edit)
    {
        for (model::Node& node : scene.Graph().nodes)
        {
            for (const auto& param : model::ParamsFor(node))
            {
                if (std::string(param.name) == "red" || std::string(param.name) == "sizeX")
                    param.set(node, param, 0.5f + 0.02f * static_cast<float>(edit));
            }
        }
        for (int frame = 0; frame < 5; ++frame)
            canvas.Plan(scene.Graph());
        yardstick.Measure();
    }

    double totalMs = 0.0;
    int count = 0;
    for (const model::Node& node : scene.Graph().nodes)
    {
        if (!thumbnails::HasObjectPreview(node))
            continue;

        ++count;
        CAPTURE(node.id);
        const Picture shown = ReadBack(canvas.previews.PictureOf(node.id).texture);
        CHECK(shown.Covered() > 0.01f);
        CHECK(shown.At(kWide - 1, 0)[3] == 255); // all of it's drawn
        const auto cost = canvas.previews.CostOf(node.id);
        REQUIRE(cost);
        totalMs += *cost;
    }
    CHECK(count == 10);

    // The budget is for a chip at full speed: a slower one gets as much more as it is slower.
    const double timesSlower = std::max(1.0, yardstick.LeastMs() / kYardstickAtFullSpeedMs);
    CAPTURE(totalMs, yardstick.LeastMs(), timesSlower);
    CHECK(totalMs <= app::NodePreviews::kBudgetMs * timesSlower);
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

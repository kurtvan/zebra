// The previews of 3D object nodes, really drawn: each shows its object.

#include "gl/GlTestContext.hpp"
#include "nodes/NodeTestKit.hpp"
#include "thumbnails/ObjectPreviewPainter.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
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

} // namespace

TEST_CASE("object previews: every type of 3D object shows something", "[gl][previews]")
{
    REQUIRE_GL();
    thumbnails::ObjectPreviewPainter painter;
    for (const model::NodeDef& def : model::NodeDefs())
    {
        test::NodeScene scene;
        const std::string node = def.type != NodeType::Viewport ? scene.Add(def.type) : "";
        if (node.empty() || !thumbnails::HasObjectPreview(scene.Node(node)))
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

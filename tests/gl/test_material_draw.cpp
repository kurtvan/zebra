// What a Material does to an object a Camera draws (scene3d/MaterialUniforms.hpp).

#include "engine/TargetStack.hpp"
#include "gl/GlTestContext.hpp"
#include "scene3d/CameraRenderer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>
#include <vector>

using namespace gv;
using scene3d::Material;

namespace {

constexpr int kSize = 32;
using Pixel = std::array<int, 3>;

/// A Camera looking at a box that fills the middle of its picture, under one sun.
struct PaintedBox {
    PaintedBox()
    {
        scene.camera.position = {0.f, 0.f, 3.f};
        scene.lights.push_back({.direction = {0.f, 0.f, 1.f}}); // full on the face it sees
        scene.objects.push_back(
            {model::NodeType::Box, "box-1", {{"sizeX", 2.f}, {"sizeY", 2.f}, {"sizeZ", 2.f}}});
    }

    /// The middle pixel with the box painted with `material`, 0 to 255.
    auto MiddleWith(const Material& material) -> Pixel
    {
        return With(material, 0, 0);
    }

    /// The pixel `right` and `up` of the middle with the box painted with `material`.
    auto With(const Material& material, int right, int up) -> Pixel
    {
        scene.objects[0].material = material;
        const engine::RenderTarget picture = targets.Take(kSize, kSize);
        camera.Draw(scene, 0.f, -1, picture.fbo, kSize, kSize);

        std::array<std::uint8_t, 4> pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
        glReadPixels(kSize / 2 + right, kSize / 2 + up, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE,
                     pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        targets.GiveBackTo(0);
        return {pixel[0], pixel[1], pixel[2]};
    }

    /// Turns the sun's brightness down to `brightness`: 0 leaves only the ambient light.
    void Dim(float brightness)
    {
        scene.lights[0].colour = {brightness, brightness, brightness};
    }

    scene3d::Scene scene;
    scene3d::CameraRenderer camera;
    engine::TargetStack targets;
};

auto Near(const Pixel& got, const Pixel& want) -> bool
{
    bool near = true;
    for (size_t i = 0; i < got.size(); ++i)
        near = near && std::abs(got[i] - want[i]) <= 2;
    return near;
}

} // namespace

TEST_CASE("material draw: an object takes its Material's colour, darker with less light", "[gl]")
{
    REQUIRE_GL();
    PaintedBox box;
    const Material orange{.colour = {1.f, 0.5f, 0.f}};
    CHECK(Near(box.MiddleWith(orange), {255, 146, 0})); // 0.5 x (1 of sun + 0.15 ambient)

    box.Dim(0.f);
    CHECK(Near(box.MiddleWith(orange), {38, 19, 0}));
}

TEST_CASE("material draw: what glows shows its own colour in the dark, on top of any light", "[gl]")
{
    REQUIRE_GL();
    PaintedBox box;
    box.Dim(0.f);
    CHECK(Near(box.MiddleWith({.colour = {0.5f, 0.f, 0.f}, .glow = 1.f}), {146, 0, 0}));

    box.Dim(0.5f);
    CHECK(Near(box.MiddleWith({.colour = {0.5f, 0.f, 0.f}, .glow = 1.f}), {210, 0, 0}));
}

TEST_CASE("material draw: an unlit object looks the same whatever the light", "[gl]")
{
    REQUIRE_GL();
    PaintedBox box;
    const Material unlit{.colour = {0.2f, 0.4f, 0.6f}, .unlit = true};

    for (const float brightness : {0.f, 1.f, 10.f})
    {
        box.Dim(brightness);
        CHECK(Near(box.MiddleWith(unlit), {51, 102, 153}));
    }
}

namespace {

/// A picture in four quarters, from the bottom left: red, green; blue, and a see-through black.
auto FourQuarters() -> GLuint
{
    constexpr int kSide = 8; // several texels each, so their middles are solid
    std::vector<std::uint8_t> pixels;

    for (int y = 0; y < kSide; ++y)
    {
        for (int x = 0; x < kSide; ++x)
        {
            const bool right = x >= kSide / 2;
            const bool top = y >= kSide / 2;
            for (const bool channel :
                 {!right && !top, right && !top, !right && top, !(right && top)})
                pixels.push_back(channel ? 255 : 0);
        }
    }

    const GLuint texture = test::Texture(kSide, kSide, pixels);
    glBindTexture(GL_TEXTURE_2D, texture);
    glGenerateMipmap(GL_TEXTURE_2D);
    glBindTexture(GL_TEXTURE_2D, 0);
    return texture;
}

/// Well inside each quarter of the picture on the box's front, from its middle.
constexpr int kAside = 5;

} // namespace

TEST_CASE("material draw: a picture covers a box the right way round, tinted by the colour", "[gl]")
{
    REQUIRE_GL();
    PaintedBox box;
    const GLuint texture = FourQuarters();
    box.camera.ShowPictures({{"image-1", texture}});
    Material material{.colour = {1.f, 0.5f, 1.f}, .unlit = true, .picture = "image-1"};

    CHECK(Near(box.With(material, -kAside, -kAside), {255, 0, 0}));
    CHECK(Near(box.With(material, kAside, -kAside), {0, 128, 0}));
    CHECK(Near(box.With(material, -kAside, kAside), {0, 0, 255}));
    CHECK(Near(box.With(material, kAside, kAside), {255, 128, 255})); // see-through: the colour

    // One nobody drew: the plain colour everywhere.
    material.picture = "image-2";
    CHECK(Near(box.With(material, -kAside, -kAside), {255, 128, 255}));
    glDeleteTextures(1, &texture);
}

TEST_CASE("material draw: the offset slides the picture, and tiling repeats it", "[gl]")
{
    REQUIRE_GL();
    PaintedBox box;
    const GLuint texture = FourQuarters();
    box.camera.ShowPictures({{"image-1", texture}});

    // Half a picture to the right: its left half is on the right, and its right half comes in on the
    // left.
    Material moved{.unlit = true, .picture = "image-1", .offset = {0.5f, 0.f}};
    moved.colour = {1.f, 1.f, 1.f};
    CHECK(Near(box.With(moved, kAside, -kAside), {255, 0, 0}));
    CHECK(Near(box.With(moved, -kAside, -kAside), {0, 255, 0}));

    // A whole one: as if it hadn't moved.
    moved.offset = {1.f, -1.f};
    CHECK(Near(box.With(moved, -kAside, -kAside), {255, 0, 0}));

    // Half a picture across: only its left half, twice as wide.
    moved.offset = {0.f, 0.f};
    moved.tile = {0.5f, 1.f};
    CHECK(Near(box.With(moved, -8, -kAside), {255, 0, 0}));

    // Many: the texture is smaller than a pixel, so it's the mean of the four from its mipmaps.
    moved.tile = {100.f, 100.f};
    // Three quarters of it solid, and a quarter of each colour.
    CHECK(Near(box.With(moved, 0, 0), {112, 112, 112}));
    glDeleteTextures(1, &texture);
}

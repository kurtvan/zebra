// What a Material does to an object a Camera draws (scene3d/MaterialUniforms.hpp).

#include "engine/TargetStack.hpp"
#include "gl/GlTestContext.hpp"
#include "scene3d/CameraRenderer.hpp"

#include <catch2/catch_test_macros.hpp>

#include <array>
#include <cmath>
#include <cstdint>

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
        scene.objects[0].material = material;
        const engine::RenderTarget picture = targets.Take(kSize, kSize);
        camera.Draw(scene, 0.f, -1, picture.fbo, kSize, kSize);

        std::array<std::uint8_t, 4> pixel{};
        glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
        glReadPixels(kSize / 2, kSize / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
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

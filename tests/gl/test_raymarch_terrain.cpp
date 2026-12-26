// Raymarch on the GPU (engine/FieldTerrain, engine/FieldPicture): a horizon, sunlit sides, colour by height and
// slope, no holes where the CPU's field says there's ground, and flying.

#include "engine/FieldPicture.hpp"
#include "gl/TestLane.hpp"
#include "model/nodes/FieldMathNode.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <cstdint>
#include <memory>
#include <tuple>
#include <vector>

using namespace gv;
using model::NodeType;

namespace {

/// A field patch ending in a Raymarch on the viewport.
struct Patch
{
    Patch()
    {
        model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
        raymarch = model::AddNode(graph, NodeType::Raymarch, 0.f, 0.f);
        model::ParamsOf<model::RaymarchParams>(*graph.Find(raymarch)).resolution = model::IsfResolution::Full;
        model::Connect(graph, raymarch, "viewport", 0);
    }
    auto Add(NodeType type, std::vector<std::string> inputs = {}) -> std::string
    {
        const std::string id = model::AddNode(graph, type, 0.f, 0.f);
        if (type == NodeType::FieldMath) // before its wires, which it records
            graph.Find(id)->params = model::FieldMathDefaults(model::FieldOp::Multiply);
        for (size_t i = 0; i < inputs.size(); ++i)
            model::Connect(graph, inputs[i], id, static_cast<int>(i));
        return id;
    }
    auto Constant(float value) -> std::string
    {
        const std::string id = Add(NodeType::Constant);
        model::ParamsOf<model::ConstantParams>(*graph.Find(id)).value = value;
        return id;
    }
    /// Noise into Octaves (8 of them): sharp hills.
    auto Hills() -> std::string
    {
        const std::string octaves = Add(NodeType::Octaves, {Add(NodeType::Noise)});
        model::ParamsOf<model::OctavesParams>(*graph.Find(octaves)).count = 8.f;
        return octaves;
    }
    /// The step drawing `height` (wired in now), plain to test: looking down from 3 up, blue sky, red ground lit
    /// straight from above, green where steep (never, unless set), no fog.
    auto Step(const std::string& height) -> engine::FieldStep
    {
        model::Connect(graph, height, raymarch, 0);
        const auto program = engine::CompileProgram(graph);
        REQUIRE(program.picture);
        REQUIRE(program.picture->steps.front().field);
        auto step = *program.picture->steps.front().field;
        auto& look = *step.terrain;
        look.y = 3.f;
        look.tilt = -60.f;
        look.sunTilt = 90.f;
        look.sunRed = look.sunGreen = look.sunBlue = look.sunStrength = look.skyBlue = 1.f;
        look.skyRed = look.skyGreen = look.fog = 0.f;
        look.lowRed = look.highRed = look.steepGreen = look.steepness = 1.f;
        look.lowGreen = look.lowBlue = look.highGreen = look.highBlue = look.steepRed = look.steepBlue = 0.f;
        return step;
    }
    model::Graph graph;
    std::string raymarch;
};

/// A picture's pixels, read back: RGBA rows from the bottom.
struct Pixels
{
    int width{0};
    std::vector<std::uint8_t> rgba;

    auto At(int x, int y) const -> std::array<int, 3>
    {
        const auto i = static_cast<size_t>((y * width + x) * 4);
        return {rgba[i], rgba[i + 1], rgba[i + 2]};
    }
    auto IsSky(int x, int y) const -> bool
    {
        const auto [red, green, blue] = At(x, y);
        return blue > 200 && red < 10 && green < 10;
    }
    /// How many pixels are clearly a different red or green from `other`'s.
    auto Differing(const Pixels& other) const -> int
    {
        int count = 0;
        for (size_t i = 0; i < rgba.size(); i += 4)
            count += std::abs(rgba[i] - other.rgba[i]) + std::abs(rgba[i + 1] - other.rgba[i + 1]) > 30 ? 1 : 0;
        return count;
    }
};

/// `step` drawn by `drawer` into a new `width` x `height` picture.
auto Render(engine::FieldPicture& drawer, const engine::FieldStep& step, int width = 64, int height = 64) -> Pixels
{
    const GLuint texture = test::Texture(width, height, {});
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    drawer.Draw(step, fbo, width, height);
    Pixels pixels{width, std::vector<std::uint8_t>(static_cast<size_t>(width * height * 4))};
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glReadPixels(0, 0, width, height, GL_RGBA, GL_UNSIGNED_BYTE, pixels.rgba.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    glDeleteTextures(1, &texture);
    return pixels;
}

/// `step` drawn once with a new shader of its own.
auto Draw(const engine::FieldStep& step, int width = 64, int height = 64) -> Pixels
{
    engine::FieldPicture drawer;
    drawer.Use(std::make_shared<engine::FieldShader>(step.function, true));
    REQUIRE(drawer.Ready());
    return Render(drawer, step, width, height);
}

/// True if the ray through picture point (u, v) meets the ground within its max distance, found on the CPU by
/// small even steps, so it can't step past a hill.
auto CpuSeesGround(const engine::FieldStep& step, float u, float v, float aspect) -> bool
{
    const auto view = engine::TerrainViewOf(*step.terrain, {}, aspect);
    const auto ray = scene3d::RayThrough(view.rays, u, v);
    for (float t = 0.f; t < step.terrain->maxDistance; t += 0.01f)
    {
        const double x = view.eye[0] + ray[0] * t, y = view.eye[1] + ray[1] * t, z = view.eye[2] + ray[2] * t;
        if (y < field::Evaluate(step.program, step.uniforms, {x, z, 0.0}).value * step.terrain->heightScale)
            return true;
    }
    return false;
}

} // namespace

TEST_CASE("raymarch: flat ground at height 0 shows a horizon across the middle, sky above and ground below", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    auto step = patch.Step(patch.Constant(0.f));
    step.terrain->tilt = 0.f;
    const auto picture = Draw(step);
    CHECK(picture.IsSky(32, 63));
    CHECK(picture.IsSky(32, 34));
    CHECK(picture.At(32, 28)[0] > 200); // red ground, lit from above
    CHECK(picture.At(32, 0)[0] > 200);
}

TEST_CASE("raymarch: the ground is lit on the side facing the sun, and its colour follows its height and slope", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    auto rising = patch.Step(patch.Add(NodeType::Position)); // the ground rises towards +x, so it faces -x
    rising.terrain->sunTilt = 0.f;
    rising.terrain->sunTurn = -90.f; // the sun in the -x direction
    CHECK(Draw(rising).At(32, 32)[0] > 150);
    rising.terrain->sunTurn = 90.f;
    CHECK(Draw(rising).At(32, 32)[0] < 20);

    // Low (-1) red, High (1) green.
    for (const auto& [height, red, green] : {std::tuple{-1.f, 255, 0}, std::tuple{1.f, 0, 255}})
    {
        auto step = patch.Step(patch.Constant(height));
        step.terrain->highRed = 0.f;
        step.terrain->highGreen = 1.f;
        const auto colour = Draw(step).At(32, 32);
        CHECK(std::abs(colour[0] - red) < 10);
        CHECK(std::abs(colour[1] - green) < 10);
    }
    // Steep ground (rising 3 per 1, about 72°) takes the steep colour (green); flat ground doesn't.
    const std::string cliff = patch.Add(NodeType::FieldMath, {patch.Add(NodeType::Position), patch.Constant(3.f)}); // x times 3
    for (const auto& [height, steep] : {std::pair{patch.Constant(0.f), false}, std::pair{cliff, true}})
    {
        auto step = patch.Step(height);
        step.terrain->steepness = 0.5f;
        const auto colour = Draw(step).At(32, 32);
        CHECK((colour[1] > colour[0]) == steep);
    }
}

TEST_CASE("raymarch: sharp Octaves hills have no holes where the field on the CPU says there's ground", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    auto step = patch.Step(patch.Hills());
    step.terrain->y = 2.2f;
    step.terrain->tilt = -10.f;
    step.terrain->ceiling = 2.5f;
    step.terrain->maxDistance = 15.f;
    const int width = 32, height = 18;
    const auto picture = Draw(step, width, height);
    int ground = 0, holes = 0;
    for (int y = 0; y < height; ++y)
    {
        for (int x = 0; x < width; ++x)
        {
            const bool cpu = CpuSeesGround(step, (x + 0.5f) / width, (y + 0.5f) / height, static_cast<float>(width) / height);
            ground += cpu ? 1 : 0;
            holes += cpu && picture.IsSky(x, y) ? 1 : 0;
        }
    }
    CHECK(ground > width * height / 4); // hills, and
    CHECK(ground < width * height);     // sky over them
    CHECK(holes == 0);
}

TEST_CASE("raymarch: a higher Height scale makes taller hills; flying moves over them and Reset flies back", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    auto step = patch.Step(patch.Hills());
    step.terrain->ceiling = 5.f;
    step.terrain->y = 4.f;
    step.terrain->tilt = -20.f;
    step.terrain->speed = 3.f;
    step.terrain->sunTilt = 30.f; // shading that shows the hills' shapes
    const auto low = Draw(step);
    step.terrain->heightScale = 2.f;
    engine::FieldPicture drawer;
    drawer.Use(std::make_shared<engine::FieldShader>(step.function, true));
    const auto high = Render(drawer, step);
    drawer.Fly(step, 3.f, 7);
    drawer.Fly(step, 3.f, 7); // the same frame again: it flies once
    const auto flown = Render(drawer, step);
    drawer.Reset();
    CHECK(low.Differing(high) > 64 * 64 / 10);
    CHECK(high.Differing(flown) > 64 * 64 / 10);
    CHECK(high.Differing(Render(drawer, step)) == 0);
}

TEST_CASE("raymarch: turning in flight carries on from where it has got to", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    auto step = patch.Step(patch.Hills());
    step.terrain->ceiling = 5.f;
    step.terrain->y = 4.f;
    step.terrain->tilt = -20.f;
    step.terrain->speed = 3.f;
    step.terrain->sunTilt = 30.f;
    engine::FieldPicture flown;
    flown.Use(std::make_shared<engine::FieldShader>(step.function, true));
    flown.Fly(step, 2.f, 1); // 6 units along -z
    step.terrain->turn = 90.f;
    step.terrain->speed = 0.f;
    flown.Fly(step, 2.f, 2);
    const auto turned = Render(flown, step);

    auto placed = step; // a camera that starts there
    placed.terrain->z = -6.f;
    CHECK(turned.Differing(Draw(placed)) < 64 * 64 / 100);
}

TEST_CASE("raymarch: on a lane, it compiles in the prepare job and draws the ground", "[gl][raymarch]")
{
    REQUIRE_GL();
    Patch patch;
    model::Connect(patch.graph, patch.Hills(), patch.raymarch, 0);
    test::TestLane lane;
    REQUIRE(lane.Prepare(1, "", engine::LanePlanOf(engine::CompileProgram(patch.graph), "scene")).ok);
    const auto centre = lane.CentreOf(1);
    CHECK(centre[0] + centre[1] + centre[2] > 30); // the ground, not black
}

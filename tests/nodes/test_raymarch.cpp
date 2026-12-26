// The Raymarch node (model/ and app/nodes/RaymarchNode.cpp), its render plan step (engine/RenderPlan's FieldStep)
// and its camera's rays (engine/FieldTerrain). Its pictures on the GPU: tests/gl/test_raymarch_terrain.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "engine/FieldTerrain.hpp"
#include "scene3d/Flight.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>
#include <numbers>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;
using model::RaymarchParams;

namespace {

/// The one picture step of `scene`'s viewport.
auto FieldOf(test::NodeScene& scene) -> engine::FieldStep
{
    const auto program = engine::CompileProgram(scene.Graph());
    REQUIRE(program.ShowsPicture());
    REQUIRE(program.picture->steps.size() == 1);
    REQUIRE(program.picture->steps[0].field);
    return *program.picture->steps[0].field;
}

void CheckNear(const engine::Vec3& a, const engine::Vec3& b)
{
    for (size_t i = 0; i < 3; ++i)
        CHECK_THAT(a[i], WithinAbs(b[i], 1e-5));
}

} // namespace

TEST_CASE("raymarch: a Height field in, a picture out, in the Fields folder; saved and read back, bad settings reported", "[node:raymarch]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Raymarch, [](model::Node& n) {
        auto& params = model::ParamsOf<RaymarchParams>(n);
        params.heightScale = 4.f;
        params.skyBlue = 0.25f;
        params.resolution = model::IsfResolution::Quarter;
    }));
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 1 + static_cast<int>(model::ParamsFor(node).size())); // the height, then its sliders
    CHECK(model::InputKind(node, 0) == model::PortKind::Field);
    CHECK(app::Ui(NodeType::Raymarch).folder == app::AddFolder::Fields);
    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(node, context).at(0).label == "Height");

    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Raymarch, {{"resolution", "tiny"}});
    CHECK(model::ParamsOf<RaymarchParams>(read).resolution == model::IsfResolution::Half); // ½ unless said
    CHECK(issues.size() == 1);
    CHECK(test::ParamErrors(NodeType::Raymarch, [](model::Node& n) { model::ParamsOf<RaymarchParams>(n).maxSteps = 5.f; }) ==
          std::vector<std::string>{"Raymarch: max steps must be between 20 and 1000."});
}

TEST_CASE("raymarch: its picture starts a branch, goes into presets, and is redrawn as Number wires move it", "[node:raymarch]")
{
    test::NodeScene scene;
    auto& graph = scene.Graph();
    const std::string raymarch = scene.Add(NodeType::Raymarch), lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Noise), raymarch, 0));
    REQUIRE(model::Connect(graph, raymarch, "viewport", 0));
    const auto step = FieldOf(scene);
    CHECK(engine::StartsPicture({engine::VideoStep{.field = step}}));
    REQUIRE(step.terrain);
    CHECK(step.divisor == 2);
    CHECK_FALSE(step.modulated);

    const auto& node = scene.Node(raymarch);
    REQUIRE(model::Connect(graph, lfo, raymarch, model::ParamInput(node, model::ParamIndex(node, "speed"))));
    const auto moved = FieldOf(scene);
    REQUIRE(moved.modulated);
    // Half its track above the slider, at depth 1.
    CHECK(engine::Modulated({engine::VideoStep{.field = moved}}, {{lfo, 1.f}}).front().field->terrain->speed == 10.f);

    // Beside a video in a preset: a picture of its own, not a second video.
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    REQUIRE(model::Connect(graph, raymarch, preset, static_cast<int>(model::PresetLayer::OnTop)));
    REQUIRE(model::Connect(graph, scene.Add(NodeType::VideoSource), preset, static_cast<int>(model::PresetLayer::Feedback)));
    CHECK(model::ValidateGraph(graph).empty());
}

TEST_CASE("raymarch: the camera looks the way it's turned and tilted and flies level",
          "[node:raymarch]")
{
    RaymarchParams params;
    params.y = 2.f;
    params.tilt = 0.f;
    params.fieldOfView = 90.f;
    auto view = engine::TerrainViewOf(params, {}, 2.f);
    CheckNear(view.rays.forward, {0.f, 0.f, -1.f});
    CheckNear(scene3d::RayThrough(view.rays, 0.5f, 0.5f), view.rays.forward);
    // A 90° field of view: the top edge looks 45° up; twice as wide as high, the right edge looks 2 across per 1 ahead.
    CheckNear(scene3d::RayThrough(view.rays, 0.5f, 1.f), {0.f, std::sqrt(0.5f), -std::sqrt(0.5f)});
    CheckNear(scene3d::RayThrough(view.rays, 1.f, 0.5f),
              {2.f / std::sqrt(5.f), 0.f, -1.f / std::sqrt(5.f)});

    params.turn = 90.f;
    params.tilt = -45.f;
    view = engine::TerrainViewOf(params, {10.0, 0.0, 0.0}, 1.f);
    CheckNear(scene3d::Rounded(view.eye), {10.f, 2.f, 0.f});
    CheckNear(view.rays.forward, {std::sqrt(0.5f), -std::sqrt(0.5f), 0.f});

    params.sunTilt = 90.f;
    CheckNear(engine::TerrainViewOf(params, {}, 1.f).toSun, {0.f, 1.f, 0.f});
}

TEST_CASE("raymarch: a flight that never turns is where the straight formula puts it",
          "[node:raymarch]")
{
    RaymarchParams params;
    params.x = 1.25f;
    params.z = -3.5f;
    params.turn = 37.0f;
    scene3d::Flight flight;
    float travelled = 0.0f;
    for (int frame = 0; frame < 64; ++frame)
    {
        flight.Fly(params.turn, 0.0f, 0.5);
        travelled += 0.5f;
    }

    const float turn = params.turn * std::numbers::pi_v<float> / 180.0f;
    const auto view = engine::TerrainViewOf(params, flight.Offset(), 1.f);
    const auto eye = scene3d::Rounded(view.eye);
    CHECK_THAT(eye[0], Catch::Matchers::WithinULP(params.x + std::sin(turn) * travelled, 1));
    CHECK_THAT(eye[2], Catch::Matchers::WithinULP(params.z - std::cos(turn) * travelled, 1));
    CHECK(eye[1] == params.y);
}

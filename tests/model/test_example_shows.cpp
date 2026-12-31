// The example shows in examples/: each opens with no problems, its music found beside it.

#include "model/PerformanceJson.hpp"
#include "model/SceneObjects.hpp"
#include "model/nodes/NodeDef.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <string>

using namespace gv::model;

TEST_CASE("the timeline example opens with its music, scene cues and a phone-sized canvas")
{
    const std::filesystem::path folder = std::string(GV_EXAMPLES_DIR) + "/timeline-render";

    const auto result = LoadPerformance(folder / "timeline-render.json");
    REQUIRE(result.ok);
    CHECK(result.issues.empty());

    const Performance& show = result.performance;
    CHECK(show.canvas == Canvas{.matchScreen = false, .width = 1080, .height = 1920});
    CHECK(show.timeline.cues.size() == 3);
    REQUIRE(show.timeline.tracks.size() == 1);
    REQUIRE(show.timeline.tracks[0].clips.size() == 1);

    const Clip& music = show.timeline.tracks[0].clips[0];
    CHECK(music.path == (folder / "beat.m4a").lexically_normal());
    CHECK_FALSE(music.missing);
}

TEST_CASE("the particles example opens: embers off a box, seen by a Camera, blown by a wave")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/particles/particles.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    const Node* particles = graph.Find("particles-1");
    REQUIRE(particles != nullptr);
    CHECK(ParamsOf<ParticlesParams>(*particles).gravity < 0.f); // they rise
    CHECK(graph.Upstream("camera-1", 2) == particles);
    CHECK(graph.Upstream("camera-1", 0)->type == NodeType::Box);
}

TEST_CASE("the particle bursts example opens: dots thrown off a sphere on each beat")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/particles/bursts.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    const Node* particles = graph.Find("particles-1");
    REQUIRE(particles != nullptr);
    CHECK(ParamsOf<ParticlesParams>(*particles).life == 2.f);
    CHECK(ParamsOf<ParticlesParams>(*particles).drag > 0.f);
    CHECK(graph.Upstream("particles-1", kEmitFromInput)->type == NodeType::Sphere);

    const int burst = ParamInput(*particles, ParamIndex(*particles, "burst"));
    CHECK(graph.Upstream("particles-1", burst)->type == NodeType::Beat);
}

TEST_CASE("the smoke example opens: a field swirls dots rising off a ball, moved by a wave")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/particles/smoke.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    const Node* particles = graph.Find("particles-1");
    REQUIRE(particles != nullptr);
    CHECK(ParamsOf<ParticlesParams>(*particles).pushMode == PushMode::Swirl);
    CHECK(graph.Upstream("particles-1", kPushInput)->type == NodeType::FieldSpace);
    CHECK(graph.Upstream("camera-1", 0) == particles);
}

TEST_CASE("the README's showpiece examples open, each one valid scene")
{
    for (const char* name : {"glowing-rings", "neon-hall", "liquid-colour"})
    {
        INFO(name);
        const std::filesystem::path folder = std::string(GV_EXAMPLES_DIR) + "/showpieces";

        const auto result = LoadPerformance(folder / (std::string(name) + ".json"));

        REQUIRE(result.ok);
        CHECK(result.issues.empty());
        REQUIRE(result.performance.scenes.size() == 1);
        CHECK(ValidateGraph(result.performance.scenes[0].graph).empty());
    }
}

TEST_CASE("the field space example opens, each of its scenes a field picture")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/field-space/field-space.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    CHECK(result.performance.scenes.size() == 5);
    for (const Scene& scene : result.performance.scenes)
    {
        INFO(scene.name);
        CHECK(ValidateGraph(scene.graph).empty());
    }
}

TEST_CASE("the shapes example opens, its pillars joined and seen twice")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/shapes/shapes.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    // A floor, a sphere, a ring and two rows of five pillars, under two lights.
    CHECK(CountObjects(graph, *graph.Find("camera-1")) == ObjectCount{13, 2});
}

TEST_CASE("the picture layers example opens: a placed picture on top of another, moved by the bass")
{
    const auto result = LoadPerformance(std::filesystem::path(
        std::string(GV_EXAMPLES_DIR) + "/picture-layers/picture-layers.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    CHECK(graph.Upstream("viewport", 0)->id == "blend-1");
    const Node* placed = graph.Upstream("blend-1", 1);
    REQUIRE(placed != nullptr);
    CHECK(placed->type == NodeType::PlacePicture);

    const int scale = ParamInput(*placed, ParamIndex(*placed, "scale"));
    CHECK(graph.Upstream(placed->id, scale)->type == NodeType::Envelope);
}

TEST_CASE("the materials example opens, one Camera's picture on three shapes another sees")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/materials/materials.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    CHECK(CountObjects(graph, *graph.Find("camera-1")) == ObjectCount{4, 1});
}

TEST_CASE("the field landscape example opens: ground, a shape, a box and a sun in one camera")
{
    const auto result = LoadPerformance(std::filesystem::path(
        std::string(GV_EXAMPLES_DIR) + "/field-landscape/field-landscape.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);
    CHECK(ValidateGraph(result.performance.scenes[0].graph).empty());
}

TEST_CASE("the Lissajous example opens: one LFO moves a picture both ways through two Sines")
{
    const auto result = LoadPerformance(
        std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/lissajous/lissajous.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    CHECK(ParamsOf<MathParams>(*graph.Find("math-1")).turns == 3.f);
    CHECK(ParamsOf<MathParams>(*graph.Find("math-2")).turns == 2.f);
    CHECK(graph.Upstream("math-1", ParamInput(*graph.Find("math-1"), 0))->id == "lfo-1");
    CHECK(graph.Upstream("math-2", ParamInput(*graph.Find("math-2"), 0))->id == "lfo-1");

    const Node& placed = *graph.Find("place-1");
    const int across = ParamInput(placed, ParamIndex(placed, "moveX"));
    const int up = ParamInput(placed, ParamIndex(placed, "moveY"));
    CHECK(graph.Upstream(placed.id, across)->id == "math-1");
    CHECK(graph.Upstream(placed.id, up)->id == "math-2");
}

TEST_CASE("the moon example opens: a Camera rides a moon round a planet it looks at")
{
    const auto result =
        LoadPerformance(std::filesystem::path(std::string(GV_EXAMPLES_DIR) + "/moon/moon.json"));
    REQUIRE(result.ok);
    CHECK(result.issues.empty());
    REQUIRE(result.performance.scenes.size() == 1);

    const Graph& graph = result.performance.scenes[0].graph;
    CHECK(ValidateGraph(graph).empty());
    CHECK(graph.Upstream("camera-1", kCameraRideOnInput)->id == "transform-2");
    CHECK(graph.Upstream("camera-1", kCameraLookAtInput)->id == "material-2");
    CHECK(ParamsOf<CameraParams>(*graph.Find("camera-1")).turnWithIt);
}

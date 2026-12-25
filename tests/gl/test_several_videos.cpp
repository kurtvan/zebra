// Scenes that show several videos at once: each picture input gets the frames of its own video,
// drawn by a whole engine (ColourVideos.hpp).

#include "gl/ColourVideos.hpp"
#include "gl/GlTestContext.hpp"

#include "model/Graph.hpp"

#include <algorithm>
#include <cmath>
#include <functional>

using namespace gv;
using model::NodeType;
using test::Colour;
using test::ColourVideos;

namespace {

constexpr double kSeconds = 0.3;

/// One scene being wired up.
struct VideoScene {
    VideoScene()
    {
        Add(NodeType::Viewport);
    }

    auto Add(NodeType type, model::NodeParams params) -> std::string
    {
        const std::string id = model::AddNode(graph, type, 0.f, 0.f);
        graph.Find(id)->params = std::move(params);
        return id;
    }

    auto Add(NodeType type) -> std::string
    {
        return model::AddNode(graph, type, 0.f, 0.f);
    }

    auto AddVideo(const std::string& name) -> std::string
    {
        return Add(NodeType::VideoSource, test::VideoNode(name).params);
    }

    /// A Blend that adds `b` to `a`, all of it.
    auto Sum(const std::string& a, const std::string& b) -> std::string
    {
        const std::string blend =
            Add(NodeType::Blend, model::BlendParams{model::BlendMode::Add, 1.f});
        Connect(a, blend, 0);
        Connect(b, blend, 1);
        return blend;
    }

    /// A switcher of videos `names`, a new one each `seconds`.
    auto AddSwitcher(const std::vector<std::string>& names, double seconds) -> std::string
    {
        model::SwitcherParams params;
        params.intervalSeconds = seconds;
        const std::string switcher = Add(NodeType::Switcher, params);
        int input = 0;

        for (const std::string& name : names)
            Connect(AddVideo(name), switcher, input++);

        return switcher;
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(graph, from, to, input));
    }

    /// A show of this scene alone.
    [[nodiscard]] auto Show() const -> model::Performance
    {
        model::Scene scene;
        scene.id = "videos";
        scene.graph = graph;
        scene.Refresh();
        model::Performance performance;
        performance.scenes.push_back(std::move(scene));
        return performance;
    }

    model::Graph graph;
};

/// A preset's picture input.
auto Layer(model::PresetLayer layer) -> int
{
    return static_cast<int>(layer);
}

auto IsColour(const Colour& shown, const Colour& wanted) -> bool
{
    constexpr int kTolerance = 6;
    return std::abs(shown.red - wanted.red) <= kTolerance &&
           std::abs(shown.green - wanted.green) <= kTolerance &&
           std::abs(shown.blue - wanted.blue) <= kTolerance;
}

/// Every frame `scene` renders is `wanted` at its centre, from the first on.
void CheckEveryFrame(const VideoScene& scene, ColourVideos& videos, const Colour& wanted)
{
    const auto frames = test::RenderFrames(scene.Show(), &videos, kSeconds);
    REQUIRE_FALSE(frames.empty());

    for (const auto& frame : frames)
    {
        const Colour centre = frame.At(0.5, 0.5);
        INFO("shown " << centre.red << ", " << centre.green << ", " << centre.blue);
        CHECK(IsColour(centre, wanted));
    }
}

} // namespace

TEST_CASE("two videos through a Blend: the picture has both", "[gl][video]")
{
    REQUIRE_GL();
    VideoScene scene;
    scene.Connect(scene.Sum(scene.AddVideo("red"), scene.AddVideo("green")), "viewport", 0);

    ColourVideos videos;
    CheckEveryFrame(scene, videos, {255, 255, 0});
    CHECK(videos.lastOnScreen == 2);
}

TEST_CASE("a placed video on top of another: each keeps to its own part", "[gl][video][place]")
{
    REQUIRE_GL();
    VideoScene scene;
    model::PlacePictureParams halfSize;
    halfSize.scale = 0.5f;
    const std::string placed = scene.Add(NodeType::PlacePicture, halfSize);
    scene.Connect(scene.AddVideo("red"), placed, 0);
    const std::string onTop =
        scene.Add(NodeType::Blend, model::BlendParams{model::BlendMode::OnTop, 1.f});
    scene.Connect(scene.AddVideo("green"), onTop, 0);
    scene.Connect(placed, onTop, 1);
    scene.Connect(onTop, "viewport", 0);

    ColourVideos videos;
    const auto frames = test::RenderFrames(scene.Show(), &videos, kSeconds);
    REQUIRE_FALSE(frames.empty());

    for (const auto& frame : frames)
    {
        CHECK(IsColour(frame.At(0.5, 0.5), {255, 0, 0}));
        CHECK(IsColour(frame.At(0.1, 0.5), {0, 255, 0}));
        CHECK(IsColour(frame.At(0.5, 0.9), {0, 255, 0}));
    }

    CHECK(videos.lastOnScreen == 2);
}

TEST_CASE("three videos through two Blends, and one wired to nothing: three play", "[gl][video]")
{
    REQUIRE_GL();
    VideoScene scene;
    const auto two = scene.Sum(scene.AddVideo("red"), scene.AddVideo("green"));
    scene.Connect(scene.Sum(two, scene.AddVideo("blue")), "viewport", 0);
    scene.AddVideo("red");

    ColourVideos videos;
    CheckEveryFrame(scene, videos, {255, 255, 255});
    CHECK(videos.mostOnScreen == 3);
}

TEST_CASE("two videos into a two-picture shader: it mixes both", "[gl][video]")
{
    REQUIRE_GL();
    VideoScene scene;
    model::IsfShaderParams params;
    params.path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/mix_two.fs";
    params.values["amount"] = {0.5f};
    const std::string mix = scene.Add(NodeType::IsfShader, params);
    scene.Connect(scene.AddVideo("red"), mix, 0);
    scene.Connect(scene.AddVideo("blue"), mix, 1);
    scene.Connect(mix, "viewport", 0);

    ColourVideos videos;
    CheckEveryFrame(scene, videos, {128, 0, 128});
}

TEST_CASE("two videos into one preset: each reaches its own input", "[gl][video]")
{
    REQUIRE_GL();
    VideoScene scene;
    model::MilkdropPresetParams params;
    params.path = std::string(GV_TEST_FIXTURES_DIR) + "/presets/feedback.milk";
    const std::string preset = scene.Add(NodeType::MilkdropPreset, params);
    const std::string half = scene.Add(NodeType::Opacity, model::OpacityParams{0.5f});
    scene.Connect(scene.AddVideo("red"), preset, Layer(model::PresetLayer::BeforeComposite));
    scene.Connect(scene.AddVideo("green"), half, 0);
    scene.Connect(half, preset, Layer(model::PresetLayer::OnTop));
    scene.Connect(preset, "viewport", 0);

    ColourVideos videos;
    const auto frames = test::RenderFrames(scene.Show(), &videos, kSeconds);
    const Colour last = frames.back().At(0.5, 0.5);
    INFO("shown " << last.red << ", " << last.green << ", " << last.blue);
    CHECK(last.red > 60);
    CHECK(std::abs(last.green - 128) <= 6);
    CHECK(last.blue < 10);
    CHECK(videos.lastOnScreen == 2);
}

TEST_CASE("two videos on two shapes: a Camera shows each on its own", "[gl][video][scene3d]")
{
    REQUIRE_GL();
    VideoScene scene;
    model::CameraParams view;
    view.y = 0.f;
    view.z = 4.f;
    view.resolution = model::IsfResolution::Full;
    const std::string camera = scene.Add(NodeType::Camera, view);
    scene.Connect(camera, "viewport", 0);
    int input = 0;

    for (const auto& [name, x] : {std::pair{"red", -1.5f}, std::pair{"green", 1.5f}})
    {
        const std::string box = scene.Add(NodeType::Box, model::BoxParams{2.f, 2.f, 2.f});
        const std::string painted =
            scene.Add(NodeType::Material, model::MaterialParams{.unlit = true});
        const std::string placed =
            scene.Add(NodeType::Transform, model::TransformParams{.moveX = x});
        scene.Connect(box, painted, model::kMaterialObjectInput);
        scene.Connect(scene.AddVideo(name), painted, model::kMaterialPictureInput);
        scene.Connect(painted, placed, 0);
        scene.Connect(placed, camera, input++);
    }

    ColourVideos videos;
    const auto frames = test::RenderFrames(scene.Show(), &videos, kSeconds);
    CHECK(IsColour(frames.back().At(0.25, 0.5), {255, 0, 0}));
    CHECK(IsColour(frames.back().At(0.75, 0.5), {0, 255, 0}));
    CHECK(videos.lastOnScreen == 2);
}

TEST_CASE("two switchers of videos in one scene: both show theirs and line up their next",
          "[gl][video]")
{
    REQUIRE_GL();
    VideoScene scene;
    const auto first = scene.AddSwitcher({"red", "none"}, 0.5);
    const auto second = scene.AddSwitcher({"green", "blue"}, 0.5);
    scene.Connect(scene.Sum(first, second), "viewport", 0);

    ColourVideos videos;
    const auto frames = test::RenderFrames(scene.Show(), &videos, 0.9);
    CHECK(IsColour(frames.front().At(0.5, 0.5), {255, 255, 0}));
    CHECK(IsColour(frames.back().At(0.5, 0.5), {0, 0, 255}));
    CHECK(videos.mostUpcoming == 2);
    CHECK(std::ranges::is_permutation(videos.switchedTo, std::vector<std::string>{"none", "blue"}));
}

TEST_CASE("the next scene's videos all keep a frame ready", "[gl][video]")
{
    REQUIRE_GL();
    VideoScene first;
    first.Connect(first.AddVideo("red"), "viewport", 0);
    VideoScene next;
    next.Connect(next.Sum(next.AddVideo("green"), next.AddVideo("blue")), "viewport", 0);

    model::Performance show = first.Show();
    show.scenes.push_back(next.Show().scenes.front());
    show.scenes.back().id = "next";

    ColourVideos videos;
    test::RenderFrames(std::move(show), &videos, kSeconds);
    CHECK(videos.lastOnScreen == 1);
    CHECK(videos.mostNearby == 2);
}

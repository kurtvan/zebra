// Scenes whose files are missing: what's left plays, drawn by a whole engine (ColourVideos.hpp).

#include "gl/ColourVideos.hpp"
#include "gl/GlTestContext.hpp"

#include "engine/Engine.hpp"
#include "model/MissingFiles.hpp"

#include <catch2/generators/catch_generators.hpp>

#include <chrono>
#include <cmath>
#include <set>
#include <thread>

using namespace gv;
using model::NodeType;
using test::Colour;
using test::ColourVideos;
using Files = std::set<std::filesystem::path>;

namespace {

constexpr Colour kBlack{0, 0, 0};
constexpr Colour kRed{255, 0, 0};
constexpr Colour kGreen{0, 255, 0};
constexpr Colour kYellow{255, 255, 0};

auto IsColour(const Colour& shown, const Colour& wanted) -> bool
{
    constexpr int kTolerance = 6;
    return std::abs(shown.red - wanted.red) <= kTolerance &&
           std::abs(shown.green - wanted.green) <= kTolerance &&
           std::abs(shown.blue - wanted.blue) <= kTolerance;
}

auto Add(model::Graph& graph, model::NodeParams params, NodeType type) -> std::string
{
    const std::string id = model::AddNode(graph, type, 0.f, 0.f);
    graph.Find(id)->params = std::move(params);
    return id;
}

/// A node of each type that draws from a file, here `file`.
auto AddFileNode(model::Graph& graph, NodeType type, const std::string& file) -> std::string
{
    switch (type)
    {
        case NodeType::Image:
            return Add(graph, model::ImageParams{.path = file}, type);
        case NodeType::IsfShader:
            return Add(graph, model::IsfShaderParams{.path = file}, type);
        case NodeType::MilkdropPreset:
            return Add(graph, model::MilkdropPresetParams{.path = file}, type);
        default:
            return Add(graph, test::VideoNode(file).params, NodeType::VideoSource);
    }
}

/// The sum of `a` and `b`, on the viewport.
void ShowSum(model::Graph& graph, const std::string& a, const std::string& b)
{
    model::AddNode(graph, NodeType::Viewport, 0.f, 0.f);
    const auto sum = Add(graph, model::BlendParams{model::BlendMode::Add, 1.f}, NodeType::Blend);
    REQUIRE(model::Connect(graph, a, sum, 0));
    REQUIRE(model::Connect(graph, b, sum, 1));
    REQUIRE(model::Connect(graph, sum, "viewport", 0));
}

/// A scene showing the sum of videos `a` and `b`.
auto SumScene(const std::string& id, const std::string& a, const std::string& b) -> model::Scene
{
    model::Scene scene;
    scene.id = id;
    const auto first = AddFileNode(scene.graph, NodeType::VideoSource, a);
    ShowSum(scene.graph, first, AddFileNode(scene.graph, NodeType::VideoSource, b));
    return scene;
}

/// `scenes` as a show checked while `missing` weren't there (CheckFiles).
auto ShowWithout(std::vector<model::Scene> scenes, const Files& missing) -> model::Performance
{
    model::Performance show;
    show.scenes = std::move(scenes);

    for (auto& scene : show.scenes)
    {
        scene.Refresh();
        scene.graph.missingFiles = missing;
        scene.missingFiles.assign(scene.entries.size(), {});

        for (size_t entry = 0; entry < scene.entries.size(); ++entry)
        {
            for (const auto& id : scene.entries[entry].nodes)
            {
                const auto file = model::PictureFileOf(*scene.graph.Find(id));

                if (missing.contains(file))
                    scene.missingFiles[entry].push_back(file);
            }

            scene.isIncomplete.push_back(!scene.missingFiles[entry].empty());
        }
    }

    return show;
}

/// Every frame `scene` renders without `missing` is `wanted` at its centre, from the first on.
void CheckEveryFrame(const model::Scene& scene, const Files& missing, const Colour& wanted)
{
    ColourVideos videos;
    const auto frames = test::RenderFrames(ShowWithout({scene}, missing), &videos, 0.2);
    REQUIRE_FALSE(frames.empty());

    for (const auto& frame : frames)
    {
        const Colour centre = frame.At(0.5, 0.5);
        INFO("shown " << centre.red << ", " << centre.green << ", " << centre.blue);
        CHECK(IsColour(centre, wanted));
    }
}

/// An engine playing live, stepped by hand.
struct LiveEngine {
    explicit LiveEngine(const model::Performance& show, bool warmsPresets = false)
    {
        engine.SetRenderSize(test::kRenderWidth, test::kRenderHeight);
        engine.SetPrewarm(warmsPresets);
        engine.SetVideoProvider(&videos);
        REQUIRE(engine.Start(3, engine::PoolConfig{3, 1, 1}));
        engine.LoadPerformance(show);
    }

    /// One frame; the colour in its middle.
    auto Step() -> Colour
    {
        engine.Tick(clock, nullptr, 0, 1.f);
        clock.Advance(1.0 / 60.0);
        const GLuint picture =
            engine.Present(std::chrono::steady_clock::now() + std::chrono::milliseconds(200));

        std::vector<std::uint8_t> pixels(size_t{test::kRenderWidth} * test::kRenderHeight * 4);
        glBindTexture(GL_TEXTURE_2D, picture);
        glGetTexImage(GL_TEXTURE_2D, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
        const size_t middle =
            (size_t{test::kRenderHeight} / 2 * test::kRenderWidth + test::kRenderWidth / 2) * 4;
        return {pixels[middle], pixels[middle + 1], pixels[middle + 2]};
    }

    /// Steps until the middle is `wanted`: false if it isn't within 5 s.
    auto Becomes(const Colour& wanted) -> bool
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);

        while (std::chrono::steady_clock::now() < deadline)
        {
            if (IsColour(Step(), wanted))
                return true;

            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        return false;
    }

    /// Triggers `scene` and steps until it's live: false if it isn't within 5 s.
    auto GoesLive(int scene) -> bool
    {
        const auto deadline = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        engine.Trigger(scene);

        while (engine.LiveScene() != scene && std::chrono::steady_clock::now() < deadline)
        {
            Step();
            std::this_thread::sleep_for(std::chrono::milliseconds(2));
        }

        return engine.LiveScene() == scene;
    }

    /// The middle is `wanted` in each of the next 20 frames.
    auto Stays(const Colour& wanted) -> bool
    {
        for (int frame = 0; frame < 20; ++frame)
        {
            if (!IsColour(Step(), wanted))
                return false;
        }

        return true;
    }

    ColourVideos videos;
    engine::EngineClock clock{engine::EngineClock::Stepped()};
    engine::Engine engine;
};

} // namespace

TEST_CASE("a missing file of any kind draws nothing, and what's beside it plays", "[gl][missing]")
{
    REQUIRE_GL();
    const auto type = GENERATE(NodeType::VideoSource, NodeType::Image, NodeType::IsfShader,
                               NodeType::MilkdropPreset);
    const bool isFirst = GENERATE(true, false);
    INFO(model::DisplayName(type) << (isFirst ? ", first" : ", second"));

    model::Scene scene;
    const auto red = AddFileNode(scene.graph, NodeType::VideoSource, "red");
    const auto gone = AddFileNode(scene.graph, type, "/gone");
    ShowSum(scene.graph, isFirst ? gone : red, isFirst ? red : gone);
    CheckEveryFrame(scene, {"/gone"}, kRed);
}

TEST_CASE("a video passes through a missing shader", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene;
    model::AddNode(scene.graph, NodeType::Viewport, 0.f, 0.f);
    const auto red = AddFileNode(scene.graph, NodeType::VideoSource, "red");
    const auto shader = AddFileNode(scene.graph, NodeType::IsfShader, "/gone.fs");
    REQUIRE(model::Connect(scene.graph, red, shader, 0));
    REQUIRE(model::Connect(scene.graph, shader, "viewport", 0));
    CheckEveryFrame(scene, {"/gone.fs"}, kRed);
}

TEST_CASE("a scene with all its files missing is black", "[gl][missing]")
{
    REQUIRE_GL();
    CheckEveryFrame(SumScene("s", "red", "green"), {"red", "green"}, kBlack);

    model::Scene preset;
    model::AddNode(preset.graph, NodeType::Viewport, 0.f, 0.f);
    const auto gone = AddFileNode(preset.graph, NodeType::MilkdropPreset, "/gone.milk");
    REQUIRE(model::Connect(preset.graph, gone, "viewport", 0));
    CheckEveryFrame(preset, {"/gone.milk"}, kBlack);
}

TEST_CASE("a preset node with no preset chosen goes live, black", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene;
    model::AddNode(scene.graph, NodeType::Viewport, 0.f, 0.f);
    const auto empty = AddFileNode(scene.graph, NodeType::MilkdropPreset, "");
    REQUIRE(model::Connect(scene.graph, empty, "viewport", 0));

    LiveEngine live(ShowWithout({scene}, {}));
    REQUIRE(live.GoesLive(0));
    CHECK(live.Stays(kBlack));
}

TEST_CASE("a preset switcher skips a preset node with no preset chosen", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene;
    model::AddNode(scene.graph, NodeType::Viewport, 0.f, 0.f);
    const auto switcher = Add(scene.graph, model::SwitcherParams{}, NodeType::Switcher);
    REQUIRE(model::Connect(scene.graph, switcher, "viewport", 0));
    const std::string preset = std::string(GV_TEST_FIXTURES_DIR) + "/presets/feedback.milk";
    int input = 0;

    for (const std::string& file : {std::string(), preset})
        REQUIRE(model::Connect(scene.graph,
                               AddFileNode(scene.graph, NodeType::MilkdropPreset, file), switcher,
                               input++));

    LiveEngine live(ShowWithout({scene}, {}));
    REQUIRE(live.GoesLive(0));
    CHECK(live.engine.LiveItem() == 1);
}

TEST_CASE("a file that comes back joins the live scene, which plays on meanwhile", "[gl][missing]")
{
    REQUIRE_GL();
    const auto scene = SumScene("s", "red", "green");
    LiveEngine live(ShowWithout({scene}, {"green"}));
    REQUIRE(live.GoesLive(0));
    REQUIRE(live.Becomes(kRed));
    CHECK(live.Stays(kRed));

    live.engine.UpdatePerformance(ShowWithout({scene}, {}));
    Colour shown = live.Step();

    for (int frame = 0; frame < 60 && !IsColour(shown, kYellow); ++frame)
    {
        CHECK(IsColour(shown, kRed)); // never black in between
        shown = live.Step();
    }

    CHECK(IsColour(shown, kYellow));
    CHECK(live.Stays(kYellow));
}

TEST_CASE("a scene's preset is warmed up although a file beside it is missing", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene = SumScene("s", "red", "/gone.mov");
    const std::string file = std::string(GV_TEST_FIXTURES_DIR) + "/presets/feedback.milk";
    const auto preset = AddFileNode(scene.graph, NodeType::MilkdropPreset, file);
    const std::string sum = scene.graph.Upstream("viewport", 0)->id;
    REQUIRE(model::Connect(scene.graph, sum, preset, 0));
    REQUIRE(model::Connect(scene.graph, preset, "viewport", 0));

    // Too far down the list to be prepared at first.
    std::vector scenes(4, SumScene("", "green", "green"));

    for (size_t index = 0; index < scenes.size(); ++index)
        scenes[index].id = "before " + std::to_string(index);

    scenes.push_back(scene);
    LiveEngine live(ShowWithout(scenes, {"/gone.mov"}), true);
    CHECK(live.engine.GetStats().warmTotal == 1);
}

TEST_CASE("a file that goes away stays on screen until the scene is left", "[gl][missing]")
{
    REQUIRE_GL();
    const std::vector scenes{SumScene("a", "red", "red"), SumScene("b", "green", "green")};
    LiveEngine live(ShowWithout(scenes, {}));
    REQUIRE(live.GoesLive(0));
    REQUIRE(live.Becomes(kRed));

    live.engine.UpdatePerformance(ShowWithout(scenes, {"red"}));
    CHECK(live.Stays(kRed));

    REQUIRE(live.GoesLive(1));
    REQUIRE(live.Becomes(kGreen));
    REQUIRE(live.Stays(kGreen)); // the outgoing scene is let go a tick after its last frame
    REQUIRE(live.GoesLive(0));
    CHECK(live.Becomes(kBlack));
}

TEST_CASE("a switcher skips videos that are missing, unless one is held", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene;
    model::AddNode(scene.graph, NodeType::Viewport, 0.f, 0.f);
    model::SwitcherParams params;
    params.intervalSeconds = 0.1;
    const auto switcher = Add(scene.graph, params, NodeType::Switcher);
    REQUIRE(model::Connect(scene.graph, switcher, "viewport", 0));
    int input = 0;

    for (const char* name : {"blue", "red", "blue", "green"})
        REQUIRE(model::Connect(scene.graph, AddFileNode(scene.graph, NodeType::VideoSource, name),
                               switcher, input++));

    // It starts on the first one that's there, from the first frame on.
    model::Scene slow = scene;
    model::ParamsOf<model::SwitcherParams>(*slow.graph.Find(switcher)).intervalSeconds = 10.0;
    CheckEveryFrame(slow, {"blue"}, kRed);

    LiveEngine live(ShowWithout({scene}, {"blue"}));
    REQUIRE(live.GoesLive(0));
    REQUIRE(live.Becomes(kRed));
    std::set<int> passed;

    for (int frame = 0; frame < 30; ++frame)
    {
        CHECK_FALSE(IsColour(live.Step(), kBlack));
        passed.insert(live.engine.Switcher(0, switcher)->passing);
    }

    CHECK(passed == std::set{1, 3});

    live.engine.ToggleSwitcherHold(0, switcher, 2);
    CHECK(live.Becomes(kBlack));
    CHECK(live.Stays(kBlack));

    live.engine.ToggleSwitcherHold(0, switcher, 2); // carries on, with those that are there
    CHECK(live.Becomes(kRed));
}

TEST_CASE("a preset switcher starts on its first preset that's there", "[gl][missing]")
{
    REQUIRE_GL();
    model::Scene scene;
    model::AddNode(scene.graph, NodeType::Viewport, 0.f, 0.f);
    const auto switcher = Add(scene.graph, model::SwitcherParams{}, NodeType::Switcher);
    REQUIRE(model::Connect(scene.graph, switcher, "viewport", 0));
    const std::string preset = std::string(GV_TEST_FIXTURES_DIR) + "/presets/feedback.milk";
    int input = 0;

    for (const std::string& file : {std::string("/gone.milk"), preset, preset})
        REQUIRE(model::Connect(scene.graph,
                               AddFileNode(scene.graph, NodeType::MilkdropPreset, file), switcher,
                               input++));

    LiveEngine live(ShowWithout({scene}, {"/gone.milk"}));
    REQUIRE(live.GoesLive(0));
    CHECK(live.engine.LiveItem() == 1);

    // A click on the missing one goes there all the same.
    live.engine.TriggerItem(0, 0);

    for (int frame = 0; frame < 300 && live.engine.LiveItem() != 0; ++frame)
    {
        live.Step();
        std::this_thread::sleep_for(std::chrono::milliseconds(5));
    }

    CHECK(live.engine.LiveItem() == 0);
}

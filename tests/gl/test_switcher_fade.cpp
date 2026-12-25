// A switcher's fade between two presets or two videos, drawn by a whole engine (engine/VideoRender, so every frame has an
// exact time): halfway it mixes both, and without a fade every frame is one preset or the other.

#include "gl/ColourVideos.hpp"
#include "gl/GlTestContext.hpp"

#include "model/Graph.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <unistd.h>

using namespace gv;

namespace {

constexpr int kFps = test::kRenderFps;

using test::Colour;
using test::ColourVideos;
using test::VideoNode;

/// The red test preset, and a copy that is green, in a folder of its own that goes with it.
struct TwoPresets {
    std::filesystem::path folder =
        std::filesystem::temp_directory_path() / ("gv_test_fade_" + std::to_string(getpid()));
    std::filesystem::path red = std::string(GV_TEST_FIXTURES_DIR) + "/presets/red.milk";
    std::filesystem::path green = folder / "green.milk";

    TwoPresets()
    {
        std::ifstream file(red);
        std::string text{std::istreambuf_iterator<char>(file), {}};
        const std::string redColour = "float3(1.0, 0.0, 0.0)";
        const auto at = text.find(redColour);
        REQUIRE(at != std::string::npos);
        text.replace(at, redColour.size(), "float3(0.0, 1.0, 0.0)");

        std::filesystem::create_directories(folder);
        std::ofstream(green) << text;
    }

    ~TwoPresets()
    {
        std::filesystem::remove_all(folder);
    }
};

/// One scene: a switcher from `red` to `green` after a second, and back, fading for `fadeSeconds`.
auto RedToGreen(const model::Node& red, const model::Node& green, double fadeSeconds)
    -> model::Performance
{
    model::Scene scene;
    scene.id = "fade";
    model::AddNode(scene.graph, model::NodeType::Viewport, 0.f, 0.f);
    const auto switcher = model::AddNode(scene.graph, model::NodeType::Switcher, 0.f, 0.f);
    auto& params = model::ParamsOf<model::SwitcherParams>(*scene.graph.Find(switcher));
    params.intervalSeconds = 1.0;
    params.fadeSeconds = fadeSeconds;
    REQUIRE(model::Connect(scene.graph, switcher, "viewport", 0));

    int input = 0;

    for (const model::Node& source : {red, green})
    {
        const auto node = model::AddNode(scene.graph, source.type, 0.f, 0.f);
        scene.graph.Find(node)->params = source.params;
        REQUIRE(model::Connect(scene.graph, node, switcher, input++));
    }

    scene.Refresh();
    model::Performance performance;
    performance.scenes.push_back(std::move(scene));
    return performance;
}

/// Lays a switcher of a green and then a red video over both presets of `performance`, fading at the
/// same pace: the presets change while the videos do.
void AddVideosOnTop(model::Performance& performance)
{
    model::Scene& scene = performance.scenes.front();
    model::Graph& graph = scene.graph;
    const auto videoSwitcher = model::AddNode(graph, model::NodeType::Switcher, 0.f, 0.f);
    graph.Find(videoSwitcher)->params = graph.Find(scene.viewportSwitcher)->params;
    int input = 0;

    for (const char* path : {"green", "red"})
    {
        const auto video = model::AddNode(graph, model::NodeType::VideoSource, 0.f, 0.f);
        model::ParamsOf<model::VideoSourceParams>(*graph.Find(video)).source.path = path;
        REQUIRE(model::Connect(graph, video, videoSwitcher, input++));
    }

    for (const auto& entry : std::vector(scene.entries))
    {
        const auto* preset = graph.Upstream(scene.viewportSwitcher, entry.input);
        const int onTop = static_cast<int>(model::PresetLayer::OnTop);
        REQUIRE(model::Connect(graph, videoSwitcher, preset->id, onTop));
    }

    scene.Refresh();
}

/// The centre of every frame of `performance`, with `videos` (may be null).
auto RenderCentres(model::Performance performance, engine::VideoProvider* videos, double seconds)
    -> std::vector<Colour>
{
    std::vector<Colour> centres;

    for (const auto& frame : test::RenderFrames(std::move(performance), videos, seconds))
        centres.push_back(frame.At(0.5, 0.5));

    return centres;
}

/// From the red preset to the green one. The next preset loads as it does live, so a change can
/// come some frames after it's due.
auto RenderPresets(double fadeSeconds) -> std::vector<Colour>
{
    const TwoPresets presets;
    const auto node = [](const std::filesystem::path& path) {
        return model::Node{.type = model::NodeType::MilkdropPreset,
                           .params = model::MilkdropPresetParams{.path = path}};
    };
    return RenderCentres(RedToGreen(node(presets.red), node(presets.green), fadeSeconds), nullptr,
                         2.0);
}

auto RenderVideos(ColourVideos& videos, double fadeSeconds, double seconds) -> std::vector<Colour>
{
    return RenderCentres(RedToGreen(VideoNode("red"), VideoNode("green"), fadeSeconds), &videos,
                         seconds);
}

auto IsRed(const Colour& c) -> bool
{
    return c.red > 250 && c.green < 5;
}

auto IsGreen(const Colour& c) -> bool
{
    return c.red < 5 && c.green > 250;
}

/// `frames` go from red to green once, over about 0.6 s, mixing both on the way.
void CheckFade(const std::vector<Colour>& frames)
{
    const auto isRed = [](const Colour& c) { return IsRed(c); };
    const auto start = std::ranges::find_if_not(frames, isRed);
    REQUIRE(start - frames.begin() >= kFps - 1); // not before the interval ends
    const auto end = std::ranges::find_if(start, frames.end(), IsGreen);
    REQUIRE(end != frames.end());

    // 0.6 s is 18 frames; the first and last few are too close to one colour to tell.
    const auto length = end - start;
    CHECK(length >= 13);
    CHECK(length <= 19);

    int lastGreen = -1;
    bool halfway = false;

    for (auto frame = start; frame != end; ++frame)
    {
        CHECK(std::abs(frame->red + frame->green - 255) <= 4); // the two shares make a whole
        CHECK(frame->green >= lastGreen);
        lastGreen = frame->green;
        halfway = halfway || std::abs(frame->green - 128) <= 12;
    }

    CHECK(halfway);
}

} // namespace

TEST_CASE("a fade between two presets mixes both, eased, and ends on the new one", "[gl]")
{
    REQUIRE_GL();
    CheckFade(RenderPresets(0.6));
}

TEST_CASE("a fade between two videos plays both while it lasts, and only then", "[gl]")
{
    REQUIRE_GL();
    ColourVideos videos;
    CheckFade(RenderVideos(videos, 0.6, 1.9)); // before the change back
    CHECK(videos.mostOnScreen == 2);
    CHECK(videos.lastOnScreen == 1);
}

TEST_CASE("a preset that fades out keeps following a video fade under it", "[gl]")
{
    REQUIRE_GL();
    const std::string red = std::string(GV_TEST_FIXTURES_DIR) + "/presets/red.milk";
    const model::Node preset{.type = model::NodeType::MilkdropPreset,
                             .params = model::MilkdropPresetParams{.path = red}};
    model::Performance performance = RedToGreen(preset, preset, 0.6);
    AddVideosOnTop(performance);
    ColourVideos videos;
    std::vector<Colour> frames = RenderCentres(std::move(performance), &videos, 1.9);

    // Both presets show the same mix of videos, from green to red, whatever their own fade is at.
    // The presets are red: a side that lost its outgoing video would turn red too soon.
    for (Colour& frame : frames)
        std::swap(frame.red, frame.green);

    CheckFade(frames);
}

TEST_CASE("a switcher fading into a Blend's A: the Blend gets the mix", "[gl]")
{
    REQUIRE_GL();
    const auto blue = std::filesystem::temp_directory_path() /
                      ("gv_test_blue_" + std::to_string(getpid()) + ".fs");
    std::ofstream(blue) << "/*{\"ISFVSN\": \"2\"}*/\n"
                           "void main() { gl_FragColor = vec4(0.0, 0.0, 1.0, 1.0); }\n";

    model::Performance performance = RedToGreen(VideoNode("red"), VideoNode("green"), 0.6);
    model::Scene& scene = performance.scenes.front();
    model::Graph& graph = scene.graph;
    const std::string switcher = graph.Upstream("viewport", 0)->id;
    const auto shader = model::AddNode(graph, model::NodeType::IsfShader, 0.f, 0.f);
    const auto blend = model::AddNode(graph, model::NodeType::Blend, 0.f, 0.f);
    model::ParamsOf<model::IsfShaderParams>(*graph.Find(shader)).path = blue;
    graph.Find(blend)->params = model::BlendParams{model::BlendMode::Add, 1.f};
    REQUIRE(model::Connect(graph, switcher, blend, 0));
    REQUIRE(model::Connect(graph, shader, blend, 1));
    REQUIRE(model::Connect(graph, blend, "viewport", 0));
    scene.Refresh();

    ColourVideos videos;
    const auto frames = RenderCentres(std::move(performance), &videos, 1.9);
    std::filesystem::remove(blue);

    CheckFade(frames);
    CHECK(std::ranges::all_of(frames, [](const Colour& c) { return c.blue > 250; }));
    CHECK(videos.mostOnScreen == 2);
}

TEST_CASE("videos without a fade cut, and one plays at a time", "[gl]")
{
    REQUIRE_GL();
    ColourVideos videos;
    const auto frames = RenderVideos(videos, 0.0, 1.9);

    CHECK(std::ranges::any_of(frames, IsGreen));
    CHECK(std::ranges::all_of(frames, [](const Colour& c) { return IsRed(c) || IsGreen(c); }));
    CHECK(videos.mostOnScreen == 1);
}

TEST_CASE("a switcher without a fade shows one preset or the other, never both", "[gl]")
{
    REQUIRE_GL();
    const auto frames = RenderPresets(0.0);
    const auto change = std::ranges::find_if(frames, IsGreen);

    CHECK(change - frames.begin() >= kFps - 1);
    CHECK(change != frames.end());
    CHECK(std::all_of(frames.begin(), change, IsRed));
    CHECK(std::ranges::all_of(frames, [](const Colour& c) { return IsRed(c) || IsGreen(c); }));
}

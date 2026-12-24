// A switcher's fade between two presets, drawn by a whole engine (engine/VideoRender, so every frame has an
// exact time): halfway it mixes both, and without a fade every frame is one preset or the other.

#include "gl/GlTestContext.hpp"

#include "engine/VideoRender.hpp"
#include "model/Graph.hpp"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iterator>
#include <unistd.h>

using namespace gv;

namespace {

constexpr int kWidth = 64;
constexpr int kHeight = 36;
constexpr int kFps = 30;

/// The red and green of a frame's centre pixel, 0 to 255.
struct Centre {
    int red{0};
    int green{0};
};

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

/// One scene: a switcher from red to green after a second, and back, fading for `fadeSeconds`.
auto RedToGreen(const TwoPresets& presets, double fadeSeconds) -> model::Performance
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

    for (const auto& path : {presets.red, presets.green})
    {
        const auto preset = model::AddNode(scene.graph, model::NodeType::MilkdropPreset, 0.f, 0.f);
        model::ParamsOf<model::MilkdropPresetParams>(*scene.graph.Find(preset)).path = path;
        REQUIRE(model::Connect(scene.graph, preset, switcher, input++));
    }

    scene.Refresh();
    model::Performance performance;
    performance.scenes.push_back(std::move(scene));
    return performance;
}

/// The centre of every frame. The next preset loads as it does live, so a change can come some frames
/// after it's due.
auto RenderCentres(double fadeSeconds, double seconds) -> std::vector<Centre>
{
    const TwoPresets presets;
    std::vector<Centre> centres;
    const engine::RenderSettings settings{kWidth, kHeight, kFps, seconds, 48000, 0, 1};
    const auto silence = [](const std::filesystem::path&) { return std::span<const float>(); };
    const auto keepCentre = [&](std::span<const std::uint8_t> bgra, long long) {
        const size_t at = (static_cast<size_t>(kHeight / 2) * kWidth + kWidth / 2) * 4;
        centres.push_back({bgra[at + 2], bgra[at + 1]});
        return true;
    };
    const auto noSound = [](std::span<const float>, int64_t, bool) { return true; };

    engine::VideoRender render(settings, RedToGreen(presets, fadeSeconds), silence, keepCentre,
                               noSound);
    REQUIRE(render.Start(nullptr));

    while (render.RenderNextFrame()) {}

    CHECK(render.Error().empty());
    return centres;
}

auto IsRed(const Centre& c) -> bool
{
    return c.red > 250 && c.green < 5;
}

auto IsGreen(const Centre& c) -> bool
{
    return c.red < 5 && c.green > 250;
}

} // namespace

TEST_CASE("a fade between two presets mixes both, eased, and ends on the new one", "[gl]")
{
    REQUIRE_GL();
    const auto frames = RenderCentres(0.6, 2.0);
    const auto isRed = [](const Centre& c) { return IsRed(c); };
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

TEST_CASE("a switcher without a fade shows one preset or the other, never both", "[gl]")
{
    REQUIRE_GL();
    const auto frames = RenderCentres(0.0, 2.0);
    const auto change = std::ranges::find_if(frames, IsGreen);

    CHECK(change - frames.begin() >= kFps - 1);
    CHECK(change != frames.end());
    CHECK(std::all_of(frames.begin(), change, IsRed));
    CHECK(std::ranges::all_of(frames, [](const Centre& c) { return IsRed(c) || IsGreen(c); }));
}

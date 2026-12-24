// An ISF shader with two image inputs on a lane's VideoChain: the second draws its own path into a
// texture of its own first. 16 x 16 throughout, so each pixel samples exactly one texel. Also DATE.

#include "engine/RenderPlan.hpp"
#include "engine/VideoChain.hpp"
#include "gl/TestLane.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <ctime>
#include <fstream>
#include <sstream>

using namespace gv;
using engine::IsfImageBranch;
using engine::VideoStep;

namespace {

constexpr int kSize = 16;
using Pixels = std::vector<std::uint8_t>;

/// An opaque video: x in red, y in green, blue a quarter.
auto Video() -> Pixels
{
    Pixels pixels;
    for (int y = 0; y < kSize; ++y)
        for (int x = 0; x < kSize; ++x)
            for (const int value : {x * 17, y * 17, 64, 255})
                pixels.push_back(static_cast<std::uint8_t>(value));
    return pixels;
}

auto Fixture(const std::string& name) -> std::shared_ptr<const isf::IsfShader>
{
    std::ifstream file(std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + name);
    std::stringstream text;
    text << file.rdbuf();

    auto parsed = isf::ParseIsf(text.str());
    REQUIRE(std::holds_alternative<isf::IsfShader>(parsed));
    return std::make_shared<const isf::IsfShader>(std::get<isf::IsfShader>(std::move(parsed)));
}

/// A step drawing `shader` as node `node`, with `images` its paths after the first input.
auto ShaderStep(const std::string& node,
                const std::shared_ptr<const isf::IsfShader>& shader,
                std::map<std::string, std::vector<float>> values = {},
                std::vector<IsfImageBranch> images = {}) -> VideoStep
{
    engine::IsfStep isf{node, node + ".fs", shader, std::move(values), 1, std::move(images)};
    return {.isf = std::move(isf)};
}

/// What a lane draws one branch with: a video, two targets and the chain, every shader compiled.
struct ChainOnTexture {
    ChainOnTexture()
    {
        for (const auto& shader : {mix, gradient, invert})
            programs.emplace(shader, std::make_shared<isf::IsfProgram>(*shader));
    }

    ~ChainOnTexture()
    {
        glDeleteTextures(1, &video);
    }

    /// Runs `steps` on the video and reads the picture back.
    auto Run(const std::vector<VideoStep>& steps) -> Pixels
    {
        chain.RunSteps(video, steps, programs, buffers, {}, picture, scratch, kSize, kSize);

        Pixels bytes(static_cast<size_t>(kSize * kSize * 4));
        glBindFramebuffer(GL_FRAMEBUFFER, picture.fbo);
        glReadPixels(0, 0, kSize, kSize, GL_RGBA, GL_UNSIGNED_BYTE, bytes.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return bytes;
    }

    /// The mix shader over the video, its second input fed by `blend`, mixed in all the way.
    auto RunMix(IsfImageBranch blend) -> Pixels
    {
        blend.input = "blendImage";
        return Run({ShaderStep("mix", mix, {{"amount", {1.f}}}, {std::move(blend)})});
    }

    std::shared_ptr<const isf::IsfShader> mix = Fixture("mix_two.fs");
    std::shared_ptr<const isf::IsfShader> gradient = Fixture("gradient.fs");
    std::shared_ptr<const isf::IsfShader> invert = Fixture("invert.fs");
    engine::VideoChain chain;
    engine::IsfPrograms programs;
    engine::IsfNodeBuffers buffers;
    GLuint video = test::Texture(kSize, kSize, Video());
    engine::TargetStack targets;
    engine::RenderTarget picture = targets.Take(kSize, kSize);
    engine::RenderTarget scratch = targets.Take(kSize, kSize);
};

/// Byte `channel` of pixel (`x`, `y`).
auto At(const Pixels& pixels, int x, int y, int channel) -> int
{
    return pixels[static_cast<size_t>(((y * kSize) + x) * 4 + channel)];
}

} // namespace

TEST_CASE("an ISF shader's second image input shows a generator's picture, not black", "[gl]")
{
    REQUIRE_GL();
    ChainOnTexture lane;

    const Pixels out = lane.RunMix(
        {.feed = engine::Feed::Video, .steps = {ShaderStep("gradient", lane.gradient)}});

    // The gradient: x in red, y in green, sampled at pixel centres.
    for (const auto& [x, y] : {std::pair{0, 15}, {7, 9}, {15, 0}})
    {
        INFO("pixel " << x << ", " << y);
        CHECK(std::abs(At(out, x, y, 0) - (x + 0.5) / kSize * 255.0) <= 1.5);
        CHECK(std::abs(At(out, x, y, 1) - (y + 0.5) / kSize * 255.0) <= 1.5);
        CHECK(At(out, x, y, 3) == 255);
    }
}

TEST_CASE("an ISF shader's second image input reads the lane's video through its own shader",
          "[gl]")
{
    REQUIRE_GL();
    ChainOnTexture lane;
    lane.chain.ReadVideoFrom(lane.video);

    const auto inverted = ShaderStep("invert", lane.invert, {{"amount", {1.f}}});
    const Pixels out = lane.RunMix({.feed = engine::Feed::Video, .steps = {inverted}});

    const Pixels video = Video();
    for (size_t i = 0; i < video.size(); ++i)
    {
        INFO("byte " << i);
        const int want = i % 4 == 3 ? 255 : 255 - video[i];
        CHECK(std::abs(out[i] - want) <= 1);
    }
}

TEST_CASE("an ISF shader's image input with nothing to show reads transparent black", "[gl]")
{
    REQUIRE_GL();
    ChainOnTexture lane;

    SECTION("nothing wired")
    {
        const Pixels out = lane.RunMix({});
        CHECK(std::ranges::all_of(out, [](std::uint8_t byte) { return byte == 0; }));
    }

    SECTION("mixed in not at all, the first input shows as it is")
    {
        const auto mix =
            ShaderStep("mix", lane.mix, {{"amount", {0.f}}}, {{.input = "blendImage"}});
        CHECK(lane.Run({mix}) == Video());
    }
}

TEST_CASE("on a lane, an ISF shader and what its second image input draws are timed apart", "[gl]")
{
    REQUIRE_GL();
    test::TestLane lane;
    engine::LanePlan plan;
    plan.picture = true;
    const auto gradient = ShaderStep("gradient", Fixture("gradient.fs"));
    const IsfImageBranch blend{"blendImage", engine::Feed::Video, {gradient}};
    const VideoStep mix = ShaderStep("mix", Fixture("mix_two.fs"), {{"amount", {1.f}}},
                                     {IsfImageBranch{"inputImage"}, blend});
    plan.branches.push_back({.steps = {mix}});
    REQUIRE(lane.Prepare(1, "", plan).ok);
    CHECK(std::abs(lane.CentreOf(1)[0] - 128) < 10); // half the gradient's red

    std::map<std::string, double> gpuMs;
    for (int round = 0; round < 60 && gpuMs.size() < 2; ++round)
    {
        glDeleteSync(lane.LastFrame(1).fence);
        for (const auto& cost : lane.lane->NodeCosts())
            if (cost.gpuMs > 0.0)
                gpuMs[cost.node] = cost.gpuMs;
    }
    CHECK(gpuMs.contains("mix"));
    CHECK(gpuMs.contains("gradient"));
}

TEST_CASE("ISF DATE is the local year, month, day and seconds since midnight", "[gl]")
{
    std::tm local{.tm_sec = 15, .tm_min = 30, .tm_hour = 21, .tm_mday = 6, .tm_mon = 10};
    local.tm_year = 2026 - 1900;
    local.tm_isdst = -1;
    const auto when = std::chrono::system_clock::from_time_t(std::mktime(&local));

    const auto date = isf::DateOf(when);
    CHECK(date == std::array<float, 4>{2026.f, 11.f, 6.f, 21 * 3600 + 30 * 60 + 15});
}

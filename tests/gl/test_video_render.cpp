// Rendering a show to MP4 (engine/VideoRender, io/VideoWriter): a scene with an ISF shader that shows its TIME and
// FRAMEINDEX, plus a sine track, renders to a file with the right frames, length, size and sound; every frame is
// drawn at exactly its time, the same every run; and a cancelled render leaves no file.

#include "gl/GlTestContext.hpp"
#include "gl/Mp4Info.hpp"

#include "engine/VideoRender.hpp"
#include "io/VideoWriter.hpp"
#include "model/Graph.hpp"

#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <numbers>
#include <unistd.h>

using namespace gv;

namespace {

constexpr int kWidth = 320;
constexpr int kHeight = 180;
constexpr int kFps = 30;
constexpr int kRate = 48000;

/// One scene: `frame_count.fs` (red: FRAMEINDEX x 16, green: TIME up to 1 s) into the Viewport; one track
/// playing "sine" from 0 s.
auto TimeShow() -> model::Performance
{
    model::Performance performance;
    model::Scene scene;
    scene.id = "time";
    model::AddNode(scene.graph, model::NodeType::Viewport, 0.f, 0.f);
    const std::string shader = model::AddNode(scene.graph, model::NodeType::IsfShader, 0.f, 0.f);
    model::ParamsOf<model::IsfShaderParams>(*scene.graph.Find(shader)).path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/frame_count.fs";
    REQUIRE(model::Connect(scene.graph, shader, "viewport", 0));
    scene.Refresh();
    performance.scenes.push_back(std::move(scene));
    model::AddTrack(performance.timeline);
    model::AddClip(performance.timeline, 0, "sine", 0.0);
    return performance;
}

/// Three seconds of a 440 Hz sine at half volume, for the clip "sine".
auto SineAudio() -> model::ClipAudio
{
    static const std::vector<float> sine = [] {
        std::vector<float> stereo(3 * kRate * 2);
        for (size_t i = 0; i < stereo.size() / 2; ++i)
            stereo[i * 2] = stereo[i * 2 + 1] = 0.5f * static_cast<float>(std::sin(2.0 * std::numbers::pi * 440.0 * static_cast<double>(i) / kRate));
        return stereo;
    }();
    return [](const std::filesystem::path& file) -> std::span<const float> { return file == "sine" ? std::span<const float>(sine) : std::span<const float>(); };
}

auto Settings(double seconds) -> engine::RenderSettings
{
    return {kWidth, kHeight, kFps, seconds, kRate, 0, 1};
}

/// A file in the temp folder, removed afterwards.
struct TempFile
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("gv_test_render_" + std::to_string(getpid()) + ".mp4");
    ~TempFile()
    {
        std::filesystem::remove(path);
    }
};

/// The centre pixel (B, G, R, A) of every frame of a render, as read back for the encoder.
auto RenderCentres(double seconds) -> std::vector<std::array<std::uint8_t, 4>>
{
    std::vector<std::array<std::uint8_t, 4>> centres;
    engine::VideoRender render(
        Settings(seconds), TimeShow(), SineAudio(),
        [&](std::span<const std::uint8_t> bgra, long long frame) {
            CHECK(frame == static_cast<long long>(centres.size())); // in order, none skipped
            const size_t at = (static_cast<size_t>(kHeight / 2) * kWidth + kWidth / 2) * 4;
            centres.push_back({bgra[at], bgra[at + 1], bgra[at + 2], bgra[at + 3]});
            return true;
        },
        [](std::span<const float>, int64_t, bool) { return true; });
    REQUIRE(render.Start(nullptr));
    while (render.RenderNextFrame())
    {
    }
    CHECK(render.Error().empty());
    return centres;
}

void MakeCurrent()
{
    SDL_GL_MakeCurrent(test::Context().window, test::Context().context);
}

} // namespace

TEST_CASE("a show renders to an MP4 with every frame, its length, its size and its sound", "[gl][render]")
{
    REQUIRE_GL();
    MakeCurrent();
    TempFile file;
    std::string error;
    auto writer = io::VideoWriter::Open({file.path, kWidth, kHeight, kFps, io::VideoCodec::H264, io::VideoQuality::Good, kRate}, error);
    REQUIRE(writer);
    engine::VideoRender render(
        Settings(2.0), TimeShow(), SineAudio(),
        [&](std::span<const std::uint8_t> bgra, long long frame) { return writer->AppendFrame(bgra, frame); },
        [&](std::span<const float> stereo, int64_t first, bool last) { return writer->AppendAudio(stereo, first, last); });
    REQUIRE(render.Start(nullptr));
    while (render.RenderNextFrame())
    {
    }
    REQUIRE(writer->Finish());
    CHECK(render.FramesRendered() == 60);

    const auto info = test::ReadMp4(file.path);
    REQUIRE(info.opened);
    CHECK(info.videoFrames == 60);
    CHECK(std::abs(info.videoSeconds - 2.0) < 1e-6);
    CHECK(info.width == kWidth);
    CHECK(info.height == kHeight);
    CHECK(info.hasAudio);
    CHECK(std::abs(info.audioSeconds - 2.0) < 0.03); // AAC works in blocks of 1024 samples
    CHECK(info.audioPeak > 0.4);                      // the sine, as heard
}

TEST_CASE("every rendered frame shows exactly its time, the same every run", "[gl][render]")
{
    REQUIRE_GL();
    MakeCurrent();
    const auto first = RenderCentres(1.0);
    REQUIRE(first.size() == 30);
    // Frame n is drawn at n / 30 s, the n-th frame its shader saw: green is TIME, red FRAMEINDEX x 16.
    for (const int frame : {0, 6, 15})
    {
        const auto& pixel = first[static_cast<size_t>(frame)];
        CHECK(std::abs(pixel[1] - static_cast<int>(std::lround(frame / 30.0 * 255.0))) <= 1);
        CHECK(std::abs(pixel[2] - frame * 16) <= 1);
    }
    CHECK(RenderCentres(1.0) == first);
}

TEST_CASE("a cancelled video leaves no file behind", "[gl][render]")
{
    REQUIRE_GL();
    MakeCurrent();
    TempFile file;
    std::string error;
    auto writer = io::VideoWriter::Open({file.path, kWidth, kHeight, kFps, io::VideoCodec::Hevc, io::VideoQuality::Best, kRate}, error);
    REQUIRE(writer);
    const std::vector<std::uint8_t> grey(static_cast<size_t>(kWidth) * kHeight * 4, 128);
    for (long long frame = 0; frame < 10; ++frame)
        REQUIRE(writer->AppendFrame(grey, frame));
    writer->Cancel();
    CHECK_FALSE(std::filesystem::exists(file.path));
}

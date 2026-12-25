// Videos in renders are frame-exact (io/VideoFrameReader, io/SteppedVideoSource, app/VideoManager on the render's
// clock). A small video with its frame number burned in as a grey level (made here with VideoWriter) shows exactly
// the expected frame in every rendered frame: at Speed 2, looping, holding its end, carrying on or restarting
// when a cue goes to another scene showing it; and the same render gives the same frames every time.

#include "gl/GlTestContext.hpp"

#include "app/VideoManager.hpp"
#include "engine/VideoRender.hpp"
#include "io/VideoFrameReader.hpp"
#include "io/VideoWriter.hpp"
#include "model/Graph.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <unistd.h>

using namespace gv;

namespace {

constexpr int kVideoFps = 10;
constexpr int kVideoFrames = 20; //!< 2 s.
constexpr int kWidth = 160;
constexpr int kHeight = 90;
constexpr int kRenderFps = 30;

/// Frame `frame` of the counter video is this grey all over.
auto GreyOfFrame(int frame) -> int
{
    return 16 + 10 * frame;
}

auto FrameOfGrey(int grey) -> int
{
    return static_cast<int>(std::lround((grey - 16) / 10.0));
}

/// The counter video: 2 s at 10 fps, frame n grey GreyOfFrame(n). Written to the temp folder, removed afterwards.
struct CounterVideo
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("gv_test_counter_" + std::to_string(getpid()) + ".mp4");

    CounterVideo()
    {
        std::string error;
        auto writer = io::VideoWriter::Open({path, kWidth, kHeight, kVideoFps, io::VideoCodec::H264, io::VideoQuality::Best, 48000}, error);
        REQUIRE(writer);
        REQUIRE(writer->AppendAudio(std::vector<float>(2 * 48000 * 2, 0.f), 0, true));
        for (int frame = 0; frame < kVideoFrames; ++frame)
        {
            std::vector<std::uint8_t> bgra(static_cast<size_t>(kWidth) * kHeight * 4, static_cast<std::uint8_t>(GreyOfFrame(frame)));
            REQUIRE(writer->AppendFrame(bgra, frame));
        }
        REQUIRE(writer->Finish());
    }
    ~CounterVideo()
    {
        std::filesystem::remove(path);
    }
};

auto Counter() -> const CounterVideo&
{
    static const CounterVideo video;
    return video;
}

/// The video frame a decoded picture shows, by its centre's grey.
auto FrameShown(CVPixelBufferRef pixels) -> int
{
    CVPixelBufferLockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
    const auto* base = static_cast<const std::uint8_t*>(CVPixelBufferGetBaseAddress(pixels));
    const size_t at = CVPixelBufferGetHeight(pixels) / 2 * CVPixelBufferGetBytesPerRow(pixels) + CVPixelBufferGetWidth(pixels) / 2 * 4;
    const int grey = base[at + 1];
    CVPixelBufferUnlockBaseAddress(pixels, kCVPixelBufferLock_ReadOnly);
    return FrameOfGrey(grey);
}

/// A scene `id` showing the counter video straight on the Viewport.
auto VideoScene(const std::string& id, double speed, bool loop, double start, bool restartOnEnter) -> model::Scene
{
    model::Scene scene;
    scene.id = id;
    model::AddNode(scene.graph, model::NodeType::Viewport, 0.f, 0.f);
    const std::string video = model::AddNode(scene.graph, model::NodeType::VideoSource, 0.f, 0.f);
    auto& params = model::ParamsOf<model::VideoSourceParams>(*scene.graph.Find(video));
    params.source.path = Counter().path;
    params.source.startSeconds = start;
    params.source.fit = model::VideoFit::Stretch;
    params.speed = speed;
    params.loop = loop;
    params.restartOnEnter = restartOnEnter;
    REQUIRE(model::Connect(scene.graph, video, "viewport", 0));
    scene.Refresh();
    return scene;
}

auto OneVideoShow(double speed, bool loop, double start = 0.0) -> model::Performance
{
    model::Performance show;
    show.scenes.push_back(VideoScene("video", speed, loop, start, true));
    return show;
}

/// Every frame of a render, whole, with the show's videos played as the app's render plays them.
auto RenderFrames(const model::Performance& show, double seconds) -> std::vector<std::vector<std::uint8_t>>
{
    std::vector<std::vector<std::uint8_t>> frames;
    const engine::VideoRender* clock = nullptr;
    app::VideoManager videos([&clock](const std::filesystem::path& file) {
        return io::CreateSteppedVideoSource(file, [&clock] { return clock->ClockSeconds(); });
    }); // declared first: outlives the render's lanes
    engine::VideoRender render(
        {kWidth, kHeight, kRenderFps, seconds, 48000, 0, 1}, show, [](const std::filesystem::path&) { return std::span<const float>(); },
        [&](std::span<const std::uint8_t> bgra, long long) {
            frames.emplace_back(bgra.begin(), bgra.end());
            return true;
        },
        [](std::span<const float>, int64_t, bool) { return true; });
    clock = &render;
    videos.SetCanvasSize(kWidth, kHeight);
    videos.Load(show);
    REQUIRE(render.Start(&videos));
    while (render.RenderNextFrame())
    {
    }
    CHECK(render.Error().empty());
    return frames;
}

/// The video frame each rendered frame shows, by its centre's grey.
auto RenderedVideoFrames(const model::Performance& show, double seconds) -> std::vector<int>
{
    std::vector<int> shown;
    for (const auto& frame : RenderFrames(show, seconds))
        shown.push_back(FrameOfGrey(frame[(static_cast<size_t>(kHeight / 2) * kWidth + kWidth / 2) * 4 + 1]));
    return shown;
}

/// The video frame showing `videoSeconds` into the counter video.
auto CounterFrameAt(double videoSeconds) -> int
{
    return std::min(kVideoFrames - 1, static_cast<int>(std::floor(videoSeconds * kVideoFps + 1e-6)));
}

void MakeCurrent()
{
    SDL_GL_MakeCurrent(test::Context().window, test::Context().context);
}

} // namespace

TEST_CASE("the frame reader gives the frame showing at any time, forward, back and after a jump", "[video]")
{
    auto reader = io::VideoFrameReader::Open(Counter().path);
    REQUIRE(reader);
    CHECK(std::abs(reader->DurationSeconds() - 2.0) < 1e-3);
    for (const double seconds : {0.0, 0.05, 0.1, 0.35, 1.0, 1.99, 0.2, 1.5, 0.0, 0.95, 5.0})
    {
        const auto frame = reader->FrameAt(seconds);
        REQUIRE(frame.pixels != nullptr);
        CHECK(FrameShown(frame.pixels) == CounterFrameAt(seconds));
    }
    CHECK_FALSE(io::VideoFrameReader::Open("/no/such/video.mp4"));
}

TEST_CASE("a rendered video at Speed 2 shows exactly the right frame, and loops", "[gl][render][video]")
{
    REQUIRE_GL();
    MakeCurrent();
    const auto shown = RenderedVideoFrames(OneVideoShow(2.0, true), 1.5);
    REQUIRE(shown.size() == 45);
    for (size_t frame = 0; frame < shown.size(); ++frame) // 2 s of video every second: it loops at 1 s
    {
        INFO("rendered frame " << frame);
        CHECK(shown[frame] == CounterFrameAt(std::fmod(2.0 * static_cast<double>(frame) / kRenderFps, 2.0)));
    }
}

TEST_CASE("a rendered video that doesn't loop plays from its start and holds its last frame", "[gl][render][video]")
{
    REQUIRE_GL();
    MakeCurrent();
    const auto shown = RenderedVideoFrames(OneVideoShow(1.0, false, 1.0), 1.5);
    REQUIRE(shown.size() == 45);
    for (size_t frame = 0; frame < shown.size(); ++frame)
    {
        INFO("rendered frame " << frame);
        CHECK(shown[frame] == CounterFrameAt(1.0 + static_cast<double>(frame) / kRenderFps));
    }
}

TEST_CASE("a cue to another scene showing the same video carries on, or restarts if it says so", "[gl][render][video]")
{
    REQUIRE_GL();
    MakeCurrent();
    for (const bool restart : {false, true})
    {
        model::Performance show;
        show.scenes.push_back(VideoScene("first", 1.0, true, 0.0, true));
        show.scenes.push_back(VideoScene("second", 1.0, true, 0.0, restart));
        model::AddCue(show.timeline, 0.0, "first");
        model::AddCue(show.timeline, 0.5, "second");
        const auto shown = RenderedVideoFrames(show, 1.0);
        REQUIRE(shown.size() == 30);
        INFO("restart on scene start: " << restart);
        CHECK(shown[14] == 4);
        CHECK(shown[15] == (restart ? 0 : 5)); // the shared video, at the cue
        CHECK(shown[29] == (restart ? 4 : 9));
    }
}

TEST_CASE("a render with two videos has the right frame of each in every frame",
          "[gl][render][video]")
{
    REQUIRE_GL();
    model::Performance show = OneVideoShow(1.0, true);
    model::Graph& graph = show.scenes.front().graph;
    const std::string first = graph.Upstream("viewport", 0)->id;
    const std::string second = model::AddNode(graph, model::NodeType::VideoSource, 0.f, 0.f);
    graph.Find(second)->params = graph.Find(first)->params;
    auto& later = model::ParamsOf<model::VideoSourceParams>(*graph.Find(second));
    later.source.startSeconds = 0.5; // a start of its own: a player of its own

    const std::string blend = model::AddNode(graph, model::NodeType::Blend, 0.f, 0.f);
    graph.Find(blend)->params = model::BlendParams{model::BlendMode::Crossfade, 0.5f};
    REQUIRE(model::Connect(graph, first, blend, 0));
    REQUIRE(model::Connect(graph, second, blend, 1));
    REQUIRE(model::Connect(graph, blend, "viewport", 0));
    show.scenes.front().Refresh();

    const auto frames = RenderFrames(show, 1.4);
    REQUIRE(frames.size() == 42);

    for (size_t i = 0; i < frames.size(); ++i)
    {
        const int firstShown = static_cast<int>(i / 3); // 30 fps of a 10 fps video
        const int secondShown = firstShown + 5;
        const int wanted = (GreyOfFrame(firstShown) + GreyOfFrame(secondShown)) / 2;
        const size_t centre = (static_cast<size_t>(kHeight / 2) * kWidth + kWidth / 2) * 4;

        INFO("frame " << i);
        CHECK(std::abs(frames[i][centre + 1] - wanted) <= 2);
    }
}

TEST_CASE("a show with a video renders the same frames every time", "[gl][render][video]")
{
    REQUIRE_GL();
    MakeCurrent();
    const auto show = OneVideoShow(1.5, true);
    const auto first = RenderFrames(show, 0.5);
    REQUIRE(first.size() == 15);
    CHECK(RenderFrames(show, 0.5) == first);
}

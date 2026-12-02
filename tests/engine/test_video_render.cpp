// The video render's pure arithmetic (engine/VideoRender.hpp): how many frames, which audio each frame lasts for,
// how long the timeline runs, and which scene the cues show when. The render itself is tested in gl/.

#include "engine/VideoRender.hpp"

#include <catch2/catch_test_macros.hpp>

#include <map>

using namespace gv;
using engine::FrameSpan;

TEST_CASE("a video has its length times its frame rate in frames, rounded up", "[render]")
{
    CHECK(engine::VideoFrameCount(2.0, 30) == 60);
    CHECK(engine::VideoFrameCount(2.0, 60) == 120);
    CHECK(engine::VideoFrameCount(1.01, 30) == 31);
    CHECK(engine::VideoFrameCount(0.1 + 0.2, 10) == 3); // 3.0000000000000004 frames is 3
    CHECK(engine::VideoFrameCount(0.0, 30) == 1);
}

TEST_CASE("each frame's audio follows on from the last, with nothing lost or repeated", "[render]")
{
    for (const int fps : {24, 30, 60})
    {
        for (const int rate : {44100, 48000})
        {
            int64_t next = 0;
            for (long long frame = 0; frame < 3 * fps; ++frame)
            {
                const FrameSpan span = engine::AudioSpanOfFrame(frame, fps, rate);
                CHECK(span.first == next);
                next = span.first + span.count;
            }
            CHECK(next == 3 * rate); // three seconds of frames hear exactly three seconds of audio
        }
    }
    CHECK(engine::AudioSpanOfFrame(1, 30, 48000) == FrameSpan{1600, 1600});
}

TEST_CASE("the timeline ends where its last clip does, trims included", "[render]")
{
    model::Timeline timeline;
    model::AddTrack(timeline);
    model::AddTrack(timeline);
    model::AddClip(timeline, 0, "/a.wav", 1.0);
    model::AddClip(timeline, 1, "/b.wav", 0.5);
    model::TrimClip(timeline, 1, 0, 0.25, 0.25);
    const std::vector<float> fourSeconds(4 * 100 * 2);
    const std::vector<float> threeSeconds(3 * 100 * 2);
    const model::ClipAudio audio = [&](const std::filesystem::path& file) -> std::span<const float> {
        return file == "/a.wav" ? fourSeconds : threeSeconds;
    };
    CHECK(engine::TimelineEndSeconds(timeline, audio, 100) == 5.0);  // 1 + 4
    model::MoveClip(timeline, 1, 0, 4.0);
    CHECK(engine::TimelineEndSeconds(timeline, audio, 100) == 6.5);  // 4 + 3 - 0.5 trimmed
    CHECK(engine::TimelineEndSeconds(model::Timeline{}, audio, 100) == 0.0);
}

TEST_CASE("the render shows the cued scene, or the one it started on before any cue", "[render]")
{
    model::Performance performance;
    for (const char* id : {"intro", "verse", "outro"})
        performance.scenes.push_back(model::Scene{.id = id});
    CHECK(engine::SceneAtSeconds(performance, 5.0, 1) == 1); // no cues: the scene it started on

    model::AddCue(performance.timeline, 2.0, "outro");
    model::AddCue(performance.timeline, 4.0, "gone");
    CHECK(engine::SceneAtSeconds(performance, 1.9, 1) == 1);
    CHECK(engine::SceneAtSeconds(performance, 2.0, 1) == 2);
    CHECK(engine::SceneAtSeconds(performance, 0.1 + 0.2 + 1.7, 1) == 2); // a frame time a hair before the cue counts
    CHECK(engine::SceneAtSeconds(performance, 5.0, 1) == 1);             // a cue for a deleted scene: keep the fallback
}

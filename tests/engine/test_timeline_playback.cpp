// Playing the timeline: the transport (engine/TimelinePlayer) driven as the audio device would.

#include "engine/TimelinePlayer.hpp"
#include "io/AudioClipCache.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cmath>
#include <fstream>
#include <numbers>
#include <thread>
#include <unistd.h>

using namespace gv;
using Catch::Approx;

namespace {

constexpr int kRate = 48000;
constexpr size_t kBlock = 512; // frames per device callback

/// A scratch folder for one test, removed afterwards.
struct TempDir
{
    std::filesystem::path path = std::filesystem::temp_directory_path() / ("gv_test_playback_" + std::to_string(getpid()));
    TempDir()
    {
        std::filesystem::create_directories(path);
    }
    ~TempDir()
    {
        std::filesystem::remove_all(path);
    }
};

/// Writes `seconds` of a mono 16-bit sine at `hz`, half as loud as it can be.
void WriteToneWav(const std::filesystem::path& file, double hz, double seconds)
{
    const auto frames = static_cast<uint32_t>(seconds * kRate);
    std::ofstream out(file, std::ios::binary);
    const auto put = [&](uint32_t value, int bytes) {
        for (int i = 0; i < bytes; ++i)
            out.put(static_cast<char>((value >> (8 * i)) & 0xff));
    };
    out.write("RIFF", 4);
    put(36 + frames * 2, 4);
    out.write("WAVEfmt ", 8);
    for (const auto [value, bytes] : {std::pair{16u, 4}, {1u, 2}, {1u, 2}, {uint32_t{kRate}, 4}, {uint32_t{kRate} * 2, 4}, {2u, 2}, {16u, 2}})
        put(value, bytes);
    out.write("data", 4);
    put(frames * 2, 4);
    for (uint32_t n = 0; n < frames; ++n)
        put(static_cast<uint16_t>(std::lround(0.5 * 32767.0 * std::sin(2.0 * std::numbers::pi * hz * n / kRate))), 2);
}

/// Decoded audio for the transport tests: a constant 1 for a second, so every frame says whether it played.
struct Ones
{
    std::vector<float> pcm = std::vector<float>(kRate * 2, 1.f);
    auto Lookup() const -> model::ClipAudio
    {
        return [this](const std::filesystem::path&) { return std::span<const float>(pcm); };
    }
};

auto OneClip() -> model::Timeline
{
    model::Timeline timeline;
    model::AddTrack(timeline, "Pad");
    model::AddClip(timeline, 0, "/pad.wav", 0.0);
    return timeline;
}

/// Device callbacks of kBlock frames, `count` of them; returns the last block.
auto Pull(engine::TimelinePlayer& player, int count) -> std::vector<float>
{
    std::vector<float> block(kBlock * 2, 99.f);
    for (int i = 0; i < count; ++i)
        player.Render(block);
    return block;
}

} // namespace

TEST_CASE("timeline playback: the playhead moves with the audio pulled, not with frames drawn", "[timeline-playback]")
{
    Ones ones;
    engine::TimelinePlayer player(kRate);
    player.SetTimeline(OneClip(), ones.Lookup());

    // Stopped: silence, and the playhead stays.
    CHECK(Pull(player, 3) == std::vector<float>(kBlock * 2, 0.f));
    CHECK(player.Seconds() == 0.0);
    CHECK(player.TakeHeard() == engine::FrameSpan{0, 0});

    player.Play();
    CHECK(Pull(player, 1) == std::vector<float>(kBlock * 2, 1.f));
    // However many ticks pass, they hear exactly what was pulled, once.
    CHECK(player.TakeHeard() == engine::FrameSpan{0, kBlock});
    CHECK(player.TakeHeard() == engine::FrameSpan{kBlock, 0});
    Pull(player, 3);
    CHECK(player.TakeHeard() == engine::FrameSpan{kBlock, 3 * kBlock});
    CHECK(player.Seconds() == Approx(4.0 * kBlock / kRate));

    // Pausing keeps the place; the clip ends at one second, then it's silence.
    player.Pause();
    Pull(player, 10);
    CHECK(player.Seconds() == Approx(4.0 * kBlock / kRate));
    player.Seek(1.0 - 256.0 / kRate);
    player.Play();
    const auto edge = Pull(player, 1);
    CHECK(edge[0] == 1.f);
    CHECK(edge[511] == 1.f);
    CHECK(edge[512] == 0.f);
    // After a seek, a tick hears the moment before the playhead.
    CHECK(player.TakeHeard() == engine::FrameSpan{kRate + 256 - kRate / 60, kRate / 60});
}

TEST_CASE("timeline playback: a loop region plays round, and muted tracks aren't heard", "[timeline-playback]")
{
    Ones ones;
    engine::TimelinePlayer player(kRate);
    player.SetTimeline(OneClip(), ones.Lookup());
    player.SetLoop(0.5, 0.5 + 300.0 / kRate);
    CHECK(player.Loop().first == Approx(0.5));
    player.Seek(0.5);
    player.Play();
    Pull(player, 1); // 512 frames: 300 to the loop's end, then 212 from its start again
    CHECK(player.Seconds() == Approx(0.5 + 212.0 / kRate));

    auto muted = OneClip();
    muted.tracks[0].mute = true;
    player.SetTimeline(muted, ones.Lookup());
    CHECK(Pull(player, 1) == std::vector<float>(kBlock * 2, 0.f));
}

TEST_CASE("timeline playback: the audio thread plays on while the timeline is edited", "[timeline-playback]")
{
    Ones ones;
    engine::TimelinePlayer player(kRate);
    player.SetTimeline(OneClip(), ones.Lookup());
    player.SetLoop(0.0, 0.5);
    player.Play();
    std::atomic<bool> stop{false};
    std::atomic<bool> wrong{false};
    std::thread device([&] {
        std::vector<float> block(kBlock * 2);
        while (!stop)
        {
            player.Render(block);
            if (block[0] != 1.f && block[0] != 0.5f)
                wrong = true;
        }
    });
    for (int i = 0; i < 2000; ++i)
    {
        auto timeline = OneClip();
        timeline.tracks[0].clips[0].gain = i % 2 == 0 ? 1.f : 0.5f;
        player.SetTimeline(timeline, ones.Lookup());
        player.TakeHeard();
    }
    stop = true;
    device.join();
    CHECK_FALSE(wrong);
}

TEST_CASE("timeline playback: clips play as decoded, read without waiting for the cache's lock", "[timeline-playback]")
{
    TempDir dir;
    WriteToneWav(dir.path / "tone.wav", 440.0, 0.5);
    auto timeline = OneClip();
    timeline.tracks[0].clips[0].path = dir.path / "tone.wav";
    io::AudioClipCache clips(kRate);
    engine::TimelinePlayer player(kRate);
    player.SetTimeline(timeline, clips.LockFreeLookup());
    player.Play();
    CHECK(Pull(player, 1) == std::vector<float>(kBlock * 2, 0.f)); // not decoded yet: silent

    clips.Request(timeline);
    clips.WaitUntilIdle();
    const auto decoded = clips.Audio(dir.path / "tone.wav");
    REQUIRE(decoded.size() == kRate); // half a second, stereo
    CHECK(clips.LockFreeLookup()(dir.path / "tone.wav").data() == decoded.data());
    const auto block = Pull(player, 1);
    CHECK(std::equal(block.begin(), block.end(), decoded.begin() + kBlock * 2));
}

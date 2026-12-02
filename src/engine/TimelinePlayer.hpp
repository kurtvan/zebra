#pragma once

// The timeline's transport: play, pause, the playhead and a loop region. The audio device pulls the mix (as
// heard: mute and solo apply) from Render on its own thread, and that moves the playhead, so playback keeps time
// with the audio, not the frame rate. Each tick, the main thread asks which frames were heard since the last
// (TakeHeard), for the Audio In nodes that follow the tracks. Render never waits for a lock or allocates.
//
// The device is the caller's: anything that calls Render (a test, the speakers) plays the timeline.

#include "model/Timeline.hpp"

#include <atomic>
#include <cstdint>
#include <memory>
#include <span>
#include <utility>
#include <vector>

namespace gv::engine {

/// Timeline frames from `first`, `count` of them.
struct FrameSpan
{
    int64_t first{0};
    int64_t count{0};

    auto operator==(const FrameSpan&) const -> bool = default;
};

class TimelinePlayer
{
public:
    /// `sampleRate`: the rate of Render's output, and of the clip audio it mixes.
    explicit TimelinePlayer(int sampleRate);
    ~TimelinePlayer();

    TimelinePlayer(const TimelinePlayer&) = delete;
    auto operator=(const TimelinePlayer&) -> TimelinePlayer& = delete;

    // --- Main thread ---

    /// What to play: `timeline`, with its clips' decoded audio from `audio`, which is called on the audio thread
    /// (so it must not lock: io::AudioClipCache::LockFreeLookup).
    void SetTimeline(const model::Timeline& timeline, model::ClipAudio audio);
    /// Loops from `start` to `end` seconds while playing; end <= start turns looping off.
    void SetLoop(double start, double end);
    auto Loop() const -> std::pair<double, double>;

    void Play();
    void Pause();
    auto Playing() const -> bool;
    /// Moves the playhead to `seconds` (at least 0).
    void Seek(double seconds);
    /// Where the playhead is, in seconds.
    auto Seconds() const -> double;

    /// The frames heard since the last call, for this tick's Audio In nodes that follow the tracks: none while
    /// paused. After a jump (a seek, or looping back) it's the 60th of a second before the playhead.
    auto TakeHeard() -> FrameSpan;

    auto SampleRate() const -> int
    {
        return m_sampleRate;
    }

    // --- Audio thread ---

    /// Fills `stereo` (interleaved) with the next frames of the mix, moving the playhead on and back to the loop's
    /// start at its end. Silence while paused.
    void Render(std::span<float> stereo);

private:
    /// What Render reads: replaced whole, never changed.
    struct Program
    {
        model::Timeline timeline;
        model::ClipAudio audio;
        int64_t loopStart{0};
        int64_t loopEnd{0}; //!< <= loopStart: no loop.
    };
    void Publish(std::unique_ptr<Program> program);
    /// Frees replaced programs Render can no longer be reading.
    void FreeRetired();
    auto Frame() const -> int64_t;

    const int m_sampleRate;
    std::atomic<const Program*> m_program{nullptr};
    std::unique_ptr<const Program> m_current; //!< Owns m_program.
    std::vector<std::pair<std::unique_ptr<const Program>, uint64_t>> m_retired; //!< With m_renders when replaced.
    std::atomic<uint64_t> m_renders{0}; //!< Counts Render's starts and ends: odd while one runs.
    std::atomic<bool> m_playing{false};
    std::atomic<int64_t> m_frame{0};  //!< The playhead, moved by Render.
    std::atomic<int64_t> m_seek{-1};  //!< A seek Render hasn't taken yet; -1: none.
    int64_t m_heardUpTo{0};           //!< Main thread: where the last TakeHeard ended.
};

} // namespace gv::engine

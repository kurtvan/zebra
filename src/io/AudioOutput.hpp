#pragma once

#include "common/Profiler.hpp"

#include <SDL.h>

#include <functional>
#include <span>
#include <string>
#include <vector>

namespace gv::io {

/// Plays audio on a macOS output device: SDL2's playback API (CoreAudio underneath) asks `render` for each block
/// of interleaved stereo floats, on its audio thread. What plays is the caller's (engine::TimelinePlayer::Render),
/// so tests drive that directly instead of the speakers.
class AudioOutput
{
public:
    using Render = std::function<void(std::span<float> stereo)>;

    explicit AudioOutput(Render render);
    ~AudioOutput();

    AudioOutput(const AudioOutput&) = delete;
    auto operator=(const AudioOutput&) -> AudioOutput& = delete;

    static auto ListDevices() -> std::vector<std::string>;

    /// Opens `name` (empty: the system default output) for stereo at `sampleRate`; SDL converts if the device
    /// runs at another. Returns false (and logs) on failure.
    auto Open(const std::string& name, int sampleRate) -> bool;
    void Close();

    auto IsOpen() const -> bool
    {
        return m_device != 0;
    }

private:
    static void Callback(void* userData, Uint8* stream, int length);

    Render m_render;
    SDL_AudioDeviceID m_device{0};
    /// The callback's trace track, made here: the callback must never allocate or lock.
    profiler::Track* m_profilerTrack{
        profiler::MakeTrack("Audio output callback", profiler::TrackKind::Thread, 4096)};
};

} // namespace gv::io

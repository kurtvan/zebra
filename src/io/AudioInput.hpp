#pragma once

#include "common/Profiler.hpp"
#include "common/SpscRingBuffer.hpp"

#include <SDL.h>

#include <atomic>
#include <chrono>
#include <cstdint>
#include <functional>
#include <memory>
#include <string>
#include <thread>
#include <vector>

namespace gv::io {

/// Captures one macOS audio input device and writes interleaved stereo float samples into a ring buffer.
///
/// Uses SDL2's capture API (CoreAudio underneath), so devices are identified by name; SDL doesn't expose
/// CoreAudio device UIDs.
///
/// Opening can block in CoreAudio for minutes (seen with other copies of the app capturing at the same time), so
/// Open asks on a helper thread and waits only `openTimeout`. A device that answers later is taken by Update.
class AudioInput
{
public:
    /// How a device is opened (SDL_OpenAudioDevice, by default): `name` (null: the system default), the spec
    /// wanted, and the spec it got. Returns the device, or 0 with `error` set. May block for a long time.
    using OpenDevice = std::function<SDL_AudioDeviceID(const char* name, const SDL_AudioSpec& want, SDL_AudioSpec& have, std::string& error)>;
    static constexpr std::chrono::milliseconds kOpenTimeout{3000};
    /// Frames in each buffer the device sends (5.3 ms at 48 kHz): audio waits in the device for up
    /// to this long, then until the engine's next tick. Smaller costs more callbacks a second.
    static constexpr int kInputBufferFrames = 256;
    static constexpr int kTestBeatSampleRate = 48000;

    explicit AudioInput(SpscRingBuffer<float>& ring, OpenDevice openDevice = {}, std::chrono::milliseconds openTimeout = kOpenTimeout);
    ~AudioInput();

    AudioInput(const AudioInput&) = delete;
    auto operator=(const AudioInput&) -> AudioInput& = delete;

    static auto ListDevices() -> std::vector<std::string>;

    /// Opens `name`, or the system default input when empty, waiting at most the open timeout. Returns false (and
    /// logs) on failure, or if the device hasn't answered by then: IsOpening() is then true, and Update() takes the
    /// device if it ever answers. While one open is still waiting, another is refused (CoreAudio is stuck anyway).
    auto Open(const std::string& name) -> bool;
    void Close(); //!< Also gives up on an open that's still waiting: a device that answers later is closed again.

    /// Plays a made-up beat (io/TestBeat.hpp) in place of a device, for smoke runs: buffers the
    /// size a device sends, at its pace, through its callback. Close stops it.
    void PlayTestBeat();

    /// Call once a frame: takes a device that answered after Open gave up waiting. Returns true when that
    /// open has just finished, opened (IsOpen()) or failed.
    auto Update() -> bool;
    /// An open that hasn't answered yet.
    auto IsOpening() const -> bool
    {
        return m_pending != nullptr;
    }

    /// Handles SDL_AUDIODEVICEREMOVED for the open device. Returns true if the device went away.
    auto HandleEvent(const SDL_Event& event) -> bool;

    auto IsOpen() const -> bool
    {
        return m_device != 0;
    }
    auto DeviceName() const -> const std::string&
    {
        return m_name;
    }
    /// When the newest samples arrived, on the profiler's clock; 0 before any did.
    auto NewestSamplesNs() const -> std::uint64_t
    {
        return m_newestSamplesNs.load(std::memory_order_relaxed);
    }

    auto SampleRate() const -> int
    {
        return m_sampleRate;
    }

private:
    struct Pending; //!< An open on the helper thread, shared with it.

    static void Callback(void* userData, Uint8* stream, int length);
    /// Starts capturing from the device `pending` opened. Returns false if it failed.
    auto Take(Pending& pending) -> bool;
    auto WantedSpec() -> SDL_AudioSpec;
    void AskForDevice(const std::shared_ptr<Pending>& pending, const SDL_AudioSpec& want);
    auto WaitForAnswer(Pending& pending) const -> bool;
    void AbandonPendingOpen();

    OpenDevice m_openDevice;
    std::chrono::milliseconds m_openTimeout;
    std::shared_ptr<Pending> m_pending;

    SpscRingBuffer<float>& m_ring;
    SDL_AudioDeviceID m_device{0};
    std::string m_name;
    int m_channels{0};
    int m_sampleRate{0};
    std::vector<float> m_stereo; //!< Audio thread scratch for mono -> stereo.
    std::atomic<std::uint64_t> m_newestSamplesNs{0}; //!< Written by the audio callback.
    /// The callback's trace track, made here: the callback must never allocate or lock.
    profiler::Track* m_profilerTrack{
        profiler::MakeTrack("Audio input callback", profiler::TrackKind::Thread, 4096)};
    /// Spreads the device's channels into stereo pairs (the first two; mono into both).
    void WriteAsStereo(const float* samples, size_t frames);

    void StopTestBeat();
    void SendTestBeatBuffers(); //!< The test beat's thread.
    std::thread m_testBeat;
    std::atomic<bool> m_testBeatPlaying{false};
};

} // namespace gv::io

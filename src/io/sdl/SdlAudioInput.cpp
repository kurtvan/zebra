#include "io/AudioInput.hpp"

#include "common/log.hpp"

#include <condition_variable>
#include <mutex>
#include <thread>
#include <utility>

namespace gv::io {

namespace {
constexpr const char* kLogCategory = "audio";

auto DisplayName(const std::string& name) -> const char*
{
    return name.empty() ? "(system default)" : name.c_str();
}

auto SdlOpenDevice(const char* name, const SDL_AudioSpec& want, SDL_AudioSpec& have, std::string& error) -> SDL_AudioDeviceID
{
    const SDL_AudioDeviceID device = SDL_OpenAudioDevice(name, 1, &want, &have, SDL_AUDIO_ALLOW_CHANNELS_CHANGE | SDL_AUDIO_ALLOW_FREQUENCY_CHANGE);
    if (device == 0)
        error = SDL_GetError(); // SDL's errors are per thread
    return device;
}
} // namespace

struct AudioInput::Pending
{
    std::string name;
    std::mutex mutex;
    std::condition_variable answered;
    bool done{false};      //!< The helper thread has its answer.
    bool abandoned{false}; //!< Nobody wants it any more: the helper closes a device that answers late.
    SDL_AudioDeviceID device{0};
    SDL_AudioSpec have{};
    std::string error;
};

AudioInput::AudioInput(SpscRingBuffer<float>& ring, OpenDevice openDevice, std::chrono::milliseconds openTimeout)
    : m_ring(ring)
    , m_openDevice(openDevice ? std::move(openDevice) : OpenDevice(&SdlOpenDevice))
    , m_openTimeout(openTimeout)
{
}

AudioInput::~AudioInput()
{
    Close();
}

auto AudioInput::ListDevices() -> std::vector<std::string>
{
    std::vector<std::string> names;
    const int count = SDL_GetNumAudioDevices(1);
    for (int i = 0; i < count; ++i)
    {
        if (const char* name = SDL_GetAudioDeviceName(i, 1))
        {
            names.emplace_back(name);
        }
    }
    return names;
}

auto AudioInput::Open(const std::string& name) -> bool
{
    if (m_pending != nullptr)
    {
        GV_LOG_WARN(kLogCategory, "not opening input \"%s\": still waiting for \"%s\" to answer",
                    DisplayName(name), DisplayName(m_pending->name));
        return false;
    }

    Close();

    // CoreAudio can take minutes to answer, so ask on a helper thread. The device opens paused,
    // so the callback (and `this`) is only used once Take starts it on this thread.
    auto pending = std::make_shared<Pending>();
    pending->name = name;
    GV_LOG_INFO(kLogCategory, "opening input \"%s\"", DisplayName(name));
    AskForDevice(pending, WantedSpec());

    const bool answered = WaitForAnswer(*pending);
    if (!answered)
    {
        m_pending = std::move(pending);
        return false;
    }

    return Take(*pending);
}

/// Stereo floats at 48 kHz, in small buffers, into Callback.
auto AudioInput::WantedSpec() -> SDL_AudioSpec
{
    SDL_AudioSpec want{};
    want.freq = 48000;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = kInputBufferFrames;
    want.callback = &AudioInput::Callback;
    want.userdata = this;
    return want;
}

/// Opens the device on a helper thread that hands it to `pending`, or closes it if nobody
/// wants it any more.
void AudioInput::AskForDevice(const std::shared_ptr<Pending>& pending, const SDL_AudioSpec& want)
{
    std::thread([pending, want, open = m_openDevice]() {
        SDL_AudioSpec have{};
        std::string error;
        const char* name = pending->name.empty() ? nullptr : pending->name.c_str();
        const SDL_AudioDeviceID device = open(name, want, have, error);

        std::lock_guard lock(pending->mutex);
        if (pending->abandoned)
        {
            if (device != 0)
                SDL_CloseAudioDevice(device);
            return;
        }

        pending->device = device;
        pending->have = have;
        pending->error = error;
        pending->done = true;
        pending->answered.notify_all();
    }).detach();
}

/// Waits at most the open timeout for `pending` to answer. Returns whether it did.
auto AudioInput::WaitForAnswer(Pending& pending) const -> bool
{
    std::unique_lock lock(pending.mutex);
    const bool answered =
        pending.answered.wait_for(lock, m_openTimeout, [&] { return pending.done; });

    if (!answered)
    {
        GV_LOG_WARN(kLogCategory,
                    "input \"%s\" hasn't answered in %lld ms (another app may be holding it); "
                    "carrying on without it",
                    DisplayName(pending.name), static_cast<long long>(m_openTimeout.count()));
    }

    return answered;
}

auto AudioInput::Update() -> bool
{
    if (m_pending == nullptr)
        return false;
    {
        std::lock_guard lock(m_pending->mutex);
        if (!m_pending->done)
            return false;
    }
    const auto pending = std::exchange(m_pending, nullptr);
    GV_LOG_INFO(kLogCategory, "input \"%s\" answered late", DisplayName(pending->name));
    Take(*pending);
    return true;
}

auto AudioInput::Take(Pending& pending) -> bool
{
    if (pending.device == 0)
    {
        GV_LOG_ERROR(kLogCategory, "could not open input \"%s\": %s", DisplayName(pending.name), pending.error.c_str());
        return false;
    }
    const SDL_AudioSpec& have = pending.have;
    if (have.channels > 2)
    {
        GV_LOG_WARN(kLogCategory, "input has %d channels; using the first two", have.channels);
    }
    m_device = pending.device;
    m_name = pending.name;
    m_channels = have.channels;
    m_sampleRate = have.freq;
    SDL_PauseAudioDevice(m_device, 0);
    GV_LOG_INFO(kLogCategory, "capturing from \"%s\": %d Hz, %d channel(s)", DisplayName(m_name), m_sampleRate, m_channels);
    return true;
}

void AudioInput::Close()
{
    StopTestBeat();
    AbandonPendingOpen();

    if (m_device == 0)
        return;

    SDL_CloseAudioDevice(m_device);
    m_device = 0;
    GV_LOG_INFO(kLogCategory, "closed input \"%s\"", m_name.c_str());
}

/// Gives up on an open still waiting: a device that answers later is closed again.
void AudioInput::AbandonPendingOpen()
{
    if (m_pending == nullptr)
        return;

    {
        std::lock_guard lock(m_pending->mutex);
        const bool answeredNotTaken = m_pending->done && m_pending->device != 0;
        if (answeredNotTaken)
            SDL_CloseAudioDevice(m_pending->device);

        m_pending->abandoned = true;
    }

    m_pending.reset();
}

auto AudioInput::HandleEvent(const SDL_Event& event) -> bool
{
    if (event.type == SDL_AUDIODEVICEREMOVED && event.adevice.iscapture && event.adevice.which == m_device)
    {
        GV_LOG_WARN(kLogCategory, "input \"%s\" was removed", m_name.c_str());
        Close();
        return true;
    }
    return false;
}

void AudioInput::Callback(void* userData, Uint8* stream, int length)
{
    auto* self = static_cast<AudioInput*>(userData);
    profiler::Zone zone("Audio in: copy samples", self->m_profilerTrack);

    const auto* samples = reinterpret_cast<const float*>(stream);
    const size_t channels = static_cast<size_t>(self->m_channels);
    const size_t frames = static_cast<size_t>(length) / sizeof(float) / channels;
    self->m_newestSamplesNs.store(profiler::NowNs(), std::memory_order_relaxed);

    if (channels == 2)
    {
        self->m_ring.Write(samples, frames * 2);
        return;
    }

    self->WriteAsStereo(samples, frames);
}

void AudioInput::WriteAsStereo(const float* samples, size_t frames)
{
    const size_t channels = static_cast<size_t>(m_channels);
    m_stereo.resize(frames * 2);

    for (size_t i = 0; i < frames; ++i)
    {
        const float left = samples[i * channels];
        const float right = channels > 1 ? samples[i * channels + 1] : left;
        m_stereo[i * 2] = left;
        m_stereo[i * 2 + 1] = right;
    }

    m_ring.Write(m_stereo.data(), m_stereo.size());
}

} // namespace gv::io

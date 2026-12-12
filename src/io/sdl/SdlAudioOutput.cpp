#include "io/AudioOutput.hpp"

#include "common/log.hpp"

namespace gv::io {

namespace {
constexpr const char* kLogCategory = "audio";
}

AudioOutput::AudioOutput(Render render)
    : m_render(std::move(render))
{
}

AudioOutput::~AudioOutput()
{
    Close();
}

auto AudioOutput::ListDevices() -> std::vector<std::string>
{
    std::vector<std::string> names;
    const int count = SDL_GetNumAudioDevices(0);
    for (int i = 0; i < count; ++i)
    {
        if (const char* name = SDL_GetAudioDeviceName(i, 0))
            names.emplace_back(name);
    }
    return names;
}

auto AudioOutput::Open(const std::string& name, int sampleRate) -> bool
{
    Close();
    SDL_AudioSpec want{};
    want.freq = sampleRate;
    want.format = AUDIO_F32SYS;
    want.channels = 2;
    want.samples = 512;
    want.callback = &AudioOutput::Callback;
    want.userdata = this;
    SDL_AudioSpec have{};
    m_device = SDL_OpenAudioDevice(name.empty() ? nullptr : name.c_str(), 0, &want, &have, 0); // SDL converts to the device
    if (m_device == 0)
    {
        GV_LOG_ERROR(kLogCategory, "could not open output \"%s\": %s", name.empty() ? "(system default)" : name.c_str(), SDL_GetError());
        return false;
    }
    SDL_PauseAudioDevice(m_device, 0);
    GV_LOG_INFO(kLogCategory, "playing to \"%s\": %d Hz", name.empty() ? "(system default)" : name.c_str(), have.freq);
    return true;
}

void AudioOutput::Close()
{
    if (m_device != 0)
    {
        SDL_CloseAudioDevice(m_device); // waits for the callback to finish
        m_device = 0;
    }
}

void AudioOutput::Callback(void* userData, Uint8* stream, int length)
{
    auto* self = static_cast<AudioOutput*>(userData);
    profiler::Zone zone("Audio out: mix the timeline", self->m_profilerTrack);

    const size_t samples = static_cast<size_t>(length) / sizeof(float);
    self->m_render(std::span<float>(reinterpret_cast<float*>(stream), samples));
}

} // namespace gv::io

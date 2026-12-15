// AudioInput's test beat: a thread that sends io/TestBeat.hpp's beat through the device callback,
// in buffers the size a device sends and at its pace, so smoke runs measure audio latency.

#include "io/AudioInput.hpp"
#include "io/TestBeat.hpp"

#include "common/log.hpp"

#include <vector>

namespace gv::io {

void AudioInput::PlayTestBeat()
{
    Close();
    m_channels = 2;
    m_sampleRate = kTestBeatSampleRate;
    m_testBeatPlaying = true;
    m_testBeat = std::thread([this] { SendTestBeatBuffers(); });
    GV_LOG_INFO("audio", "playing a test beat in place of an input device");
}

void AudioInput::StopTestBeat()
{
    if (!m_testBeat.joinable())
        return;

    m_testBeatPlaying = false;
    m_testBeat.join();
}

/// One buffer every kInputBufferFrames frames of audio time, on a steady schedule.
void AudioInput::SendTestBeatBuffers()
{
    using Clock = std::chrono::steady_clock;
    const auto bufferTime = std::chrono::nanoseconds(
        static_cast<long long>(1e9 * kInputBufferFrames / kTestBeatSampleRate));

    std::vector<float> buffer(kInputBufferFrames * 2);
    std::uint64_t sentFrames = 0;
    auto due = Clock::now() + bufferTime;

    while (m_testBeatPlaying)
    {
        std::this_thread::sleep_until(due);
        due += bufferTime;

        FillTestBeat(buffer.data(), kInputBufferFrames, sentFrames, kTestBeatSampleRate);
        sentFrames += kInputBufferFrames;

        const int bytes = static_cast<int>(buffer.size() * sizeof(float));
        Callback(this, reinterpret_cast<Uint8*>(buffer.data()), bytes);
    }
}

} // namespace gv::io

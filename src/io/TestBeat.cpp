// A made-up beat for runs with no audio device: a decaying low sine on every beat.

#include "io/TestBeat.hpp"

#include <cmath>
#include <numbers>

namespace gv::io {

namespace {

constexpr double kKickHz = 55.0;
constexpr double kKickDecaySeconds = 0.08;
constexpr double kKickLevel = 0.8;

/// The kick's sample `sinceBeat` seconds after its beat.
auto KickAt(double sinceBeat) -> float
{
    const double tone = std::sin(2.0 * std::numbers::pi * kKickHz * sinceBeat);
    const double envelope = std::exp(-sinceBeat / kKickDecaySeconds);

    return static_cast<float>(kKickLevel * tone * envelope);
}

} // namespace

void FillTestBeat(float* stereo, std::size_t frames, std::uint64_t firstFrame, int sampleRate)
{
    const double beatSeconds = 60.0 / kTestBeatsPerMinute;

    for (std::size_t i = 0; i < frames; ++i)
    {
        const double seconds = static_cast<double>(firstFrame + i) / sampleRate;
        const float sample = KickAt(std::fmod(seconds, beatSeconds));

        stereo[i * 2] = sample;
        stereo[i * 2 + 1] = sample;
    }
}

} // namespace gv::io

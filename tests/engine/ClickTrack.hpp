#pragma once

// Synthetic click tracks for the beat tests: a kick-like click on chosen beats, as stereo audio.

#include <cmath>
#include <cstddef>
#include <numbers>
#include <vector>

namespace gv::test {

constexpr int kRate = 48000;

/// A kick-like click at each of `clicks` (seconds), over `seconds` of stereo audio: a 30 ms burst
/// of 80 Hz with a sharp attack and a bright tick on top.
inline auto ClickTrack(const std::vector<double>& clicks, double seconds) -> std::vector<float>
{
    std::vector<float> stereo(static_cast<size_t>(seconds * kRate) * 2, 0.f);
    const auto clickFrames = static_cast<size_t>(0.03 * kRate);

    for (double click : clicks)
    {
        const auto start = static_cast<size_t>(std::llround(click * kRate));

        for (size_t i = 0; i < clickFrames && (start + i) * 2 < stereo.size(); ++i)
        {
            const double t = static_cast<double>(i) / kRate;
            const double decay = std::exp(-t / 0.008);
            const double thump = std::sin(2.0 * std::numbers::pi * 80.0 * t);
            const double tick = std::sin(2.0 * std::numbers::pi * 3000.0 * t);
            const auto sample = static_cast<float>(0.6 * decay * (thump + 0.5 * tick));
            stereo[(start + i) * 2] += sample;
            stereo[(start + i) * 2 + 1] += sample;
        }
    }

    return stereo;
}

/// Clicks every beat at `bpm` from `from` to `to` seconds.
inline auto SteadyClicks(double bpm, double from, double to) -> std::vector<double>
{
    std::vector<double> clicks;

    for (double at = from; at < to; at += 60.0 / bpm)
        clicks.push_back(at);

    return clicks;
}

} // namespace gv::test

#pragma once

// The audio's spectrum over time: stereo samples in, one frame of FFT magnitudes every hop out. The
// engine's one FFT; the Beat node's tracker (BeatTracker) reads it. Pure (no audio device, no GL).

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <vector>

namespace gv::engine {

class AudioSpectrum
{
public:
    static constexpr int kSize = 1024; //!< Samples per FFT window: 21 ms at 48 kHz.
    static constexpr int kHop = 256;   //!< Samples between frames: 5.3 ms at 48 kHz.
    static constexpr int kBins = kSize / 2;

    AudioSpectrum();
    ~AudioSpectrum();
    AudioSpectrum(AudioSpectrum&&) noexcept;
    auto operator=(AudioSpectrum&&) noexcept -> AudioSpectrum&;

    /// Called with each finished frame's magnitudes (kBins of them) and the sample count, from the
    /// first sample ever added, at the end of its window.
    using FrameReady =
        std::function<void(std::span<const float> magnitudes, std::int64_t endSample)>;

    /// Adds `stereo` (interleaved left, right samples), mixed to mono, and calls `ready` for every
    /// frame it completes.
    void AddSamples(std::span<const float> stereo, const FrameReady& ready);

    /// Back to no samples heard.
    void Reset();

private:
    void MeasureFrame(const FrameReady& ready);

    struct Fft; // AudioSpectrum.cpp: Accelerate's setup and buffers
    std::unique_ptr<Fft> m_fft;
    std::vector<float> m_window; //!< The last kSize mono samples, a ring.
    int m_writeAt{0};            //!< Where the ring's next sample goes: its oldest.
    int m_filled{0};             //!< Samples in m_window, up to kSize.
    int m_sinceFrame{0};         //!< Samples added since the last frame.
    std::int64_t m_samplesAdded{0};
    std::vector<float> m_magnitudes;
};

} // namespace gv::engine

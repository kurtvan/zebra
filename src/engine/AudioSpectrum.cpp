// The audio's spectrum over time, with Accelerate's real FFT (vDSP) on a Hann window.

#include "engine/AudioSpectrum.hpp"

#include <Accelerate/Accelerate.h>

#include <algorithm>

namespace gv::engine {

namespace {

constexpr vDSP_Length kLog2Size = 10; // 2^10 = AudioSpectrum::kSize
static_assert(1 << kLog2Size == AudioSpectrum::kSize);

} // namespace

struct AudioSpectrum::Fft {
    FFTSetup setup{vDSP_create_fftsetup(kLog2Size, kFFTRadix2)};
    std::vector<float> hann = std::vector<float>(kSize);
    std::vector<float> windowed = std::vector<float>(kSize);
    std::vector<float> real = std::vector<float>(kBins);
    std::vector<float> imaginary = std::vector<float>(kBins);

    Fft()
    {
        vDSP_hann_window(hann.data(), kSize, vDSP_HANN_NORM);
    }
    ~Fft()
    {
        vDSP_destroy_fftsetup(setup);
    }
    Fft(const Fft&) = delete;
    auto operator=(const Fft&) -> Fft& = delete;
};

AudioSpectrum::AudioSpectrum()
    : m_fft(std::make_unique<Fft>())
    , m_window(kSize, 0.f)
    , m_magnitudes(kBins, 0.f)
{
}

AudioSpectrum::~AudioSpectrum() = default;
AudioSpectrum::AudioSpectrum(AudioSpectrum&&) noexcept = default;
auto AudioSpectrum::operator=(AudioSpectrum&&) noexcept -> AudioSpectrum& = default;

void AudioSpectrum::AddSamples(std::span<const float> stereo, const FrameReady& ready)
{
    for (size_t i = 0; i + 1 < stereo.size(); i += 2)
    {
        const float mono = 0.5f * (stereo[i] + stereo[i + 1]);

        m_window[static_cast<size_t>(m_writeAt)] = mono;
        m_writeAt = (m_writeAt + 1) % kSize;
        m_filled = std::min(m_filled + 1, kSize);
        ++m_samplesAdded;
        ++m_sinceFrame;

        const bool frameDue = m_filled == kSize && m_sinceFrame >= kHop;

        if (frameDue)
            MeasureFrame(ready);
    }
}

void AudioSpectrum::Reset()
{
    std::fill(m_window.begin(), m_window.end(), 0.f);
    m_writeAt = 0;
    m_filled = 0;
    m_sinceFrame = 0;
    m_samplesAdded = 0;
}

/// The window's magnitudes, scaled so a full-scale sine's bin is about 1.
void AudioSpectrum::MeasureFrame(const FrameReady& ready)
{
    Fft& fft = *m_fft;
    m_sinceFrame = 0;

    // The ring from its oldest sample (where the next is written) round to its newest.
    const auto oldest = m_window.begin() + m_writeAt;
    std::copy(oldest, m_window.end(), fft.windowed.begin());
    std::copy(m_window.begin(), oldest, fft.windowed.begin() + (kSize - m_writeAt));
    vDSP_vmul(fft.windowed.data(), 1, fft.hann.data(), 1, fft.windowed.data(), 1, kSize);

    DSPSplitComplex split{fft.real.data(), fft.imaginary.data()};
    vDSP_ctoz(reinterpret_cast<const DSPComplex*>(fft.windowed.data()), 2, &split, 1, kBins);
    vDSP_fft_zrip(fft.setup, &split, 1, kLog2Size, FFT_FORWARD);

    split.imagp[0] = 0.f; // packed Nyquist: not a magnitude of bin 0
    vDSP_zvabs(&split, 1, m_magnitudes.data(), 1, kBins);

    const float scale = 1.f / static_cast<float>(kSize);
    vDSP_vsmul(m_magnitudes.data(), 1, &scale, m_magnitudes.data(), 1, kBins);

    ready(m_magnitudes, m_samplesAdded);
}

} // namespace gv::engine

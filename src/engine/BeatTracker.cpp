// The Beat node's tracker. Onsets are the kick and bass getting louder (spectral flux below 250
// Hz). BeatDetektor proposes a tempo from the whole spectrum; it locks once the recent onsets fall
// on that tempo's beats, and from then each onset near a predicted beat pulls the beat's phase and
// length a little toward it.

#include "engine/BeatTracker.hpp"

#include <BeatDetektor.h>

#include <algorithm>
#include <cmath>

namespace gv::engine {

namespace {

// BeatDetektor hears one octave of tempos (its maximum must be under twice its minimum); this one
// holds 90, 120 and 174 BPM. Slower or faster music is heard at double or half speed.
constexpr float kSlowestBpm = 88.f;
constexpr float kFastestBpm = 175.f;
constexpr double kLongestBeat = 60.0 / kSlowestBpm;
constexpr double kShortestBeat = 60.0 / kFastestBpm;

constexpr double kOnsetTopHz = 250.0; //!< Onsets come from the kick and bass, below this.
constexpr float kLogScale = 1000.f;   //!< Magnitudes as log(1 + this * magnitude).
constexpr double kFluxAverageSeconds = 0.25;
constexpr double kStrengthSeconds = 4.0; //!< How long a strong onset sets what strength 1 is.
constexpr float kThresholdOverAverage = 1.5f;
constexpr float kMinimumFlux = 1.f;      //!< Below this it's noise, not an onset.
constexpr double kOnsetGapSeconds = 0.1; //!< The shortest time between two onsets.
/// How long after a sound starts its frame crosses the threshold: a frame's time is its window's
/// end, and the Hann window hides a sound until it's some way in.
constexpr double kOnsetDelaySeconds = 0.003;
constexpr size_t kOnsetsKept = 9; //!< 8 gaps between onsets to check a tempo against.

constexpr double kFitTolerance = 0.1; //!< Of a beat: a gap this near whole beats fits a tempo.
constexpr double kFitShare = 0.75;    //!< The share of gaps that must fit to lock.
constexpr double kQuietBeats = 8.0;   //!< Beats without an onset before the beat counts as lost.
constexpr double kBeatWindow = 0.15;  //!< Of a beat: onsets this near a predicted beat move it.
constexpr double kPhaseGain = 0.3;    //!< How far one onset pulls the beat's time toward it.
constexpr double kPeriodGain = 0.1;   //!< ...and its length.
constexpr float kOnBeatStep = 0.2f;   //!< How much one onset moves the on-beat share.
constexpr float kLostBelow = 0.5f;    //!< An on-beat share below this unlocks.

/// A first-order smoother's step toward a new value, for a time constant of `seconds`.
auto SmoothingStep(double elapsedSeconds, double seconds) -> float
{
    return static_cast<float>(1.0 - std::exp(-elapsedSeconds / seconds));
}

} // namespace

BeatTracker::BeatTracker()
    : m_detektor(std::make_unique<BeatDetektor>(kSlowestBpm, kFastestBpm))
    , m_lastLogMagnitudes(AudioSpectrum::kBins, 0.f)
{
}

BeatTracker::~BeatTracker() = default;
BeatTracker::BeatTracker(BeatTracker&&) noexcept = default;
auto BeatTracker::operator=(BeatTracker&&) noexcept -> BeatTracker& = default;

void BeatTracker::Listen(std::span<const float> stereo, int sampleRate)
{
    const bool rateChanged = sampleRate != m_sampleRate;

    if (rateChanged)
        Reset();

    m_sampleRate = sampleRate;
    m_spectrum.AddSamples(stereo,
                          [this](std::span<const float> magnitudes, std::int64_t endSample) {
                              ReadFrame(magnitudes, endSample);
                          });
    m_secondsHeard += static_cast<double>(stereo.size() / 2) / m_sampleRate;
}

void BeatTracker::Reset()
{
    *this = BeatTracker();
}

auto BeatTracker::StateAhead(double leadSeconds) const -> BeatState
{
    BeatState state;
    state.locked = m_locked;
    state.bpm = m_beatSeconds > 0.0 ? 60.0 / m_beatSeconds : 0.0;
    state.beatSeconds = m_beatSeconds > 0.0 ? m_beatSeconds : 0.5;

    if (m_locked)
    {
        const double beats = (m_secondsHeard + leadSeconds - m_anchor) / m_beatSeconds;
        state.phase = beats - std::floor(beats);
        state.secondsSinceBeat = state.phase * m_beatSeconds;
        state.strength = m_beatStrength;
        return state;
    }

    if (m_onsets.empty())
        return state;

    state.secondsSinceBeat = m_secondsHeard - m_onsets.back();
    const double beats = state.secondsSinceBeat / state.beatSeconds;
    state.phase = beats - std::floor(beats);
    state.strength = m_lastStrength;
    return state;
}

void BeatTracker::ReadFrame(std::span<const float> magnitudes, std::int64_t endSample)
{
    const double frameEnd = static_cast<double>(endSample) / m_sampleRate;
    const float flux = MeasureFlux(magnitudes);

    FindOnset(flux, frameEnd);
    FollowTempo(magnitudes, frameEnd);
}

/// How much louder the kick and bass got since the last frame, summed over the bins that got
/// louder.
auto BeatTracker::MeasureFlux(std::span<const float> magnitudes) -> float
{
    const double binHz = static_cast<double>(m_sampleRate) / AudioSpectrum::kSize;
    const auto topBin = std::min(magnitudes.size(), static_cast<size_t>(kOnsetTopHz / binHz) + 1);
    float flux = 0.f;

    for (size_t bin = 1; bin < topBin; ++bin)
    {
        const float logMagnitude = std::log1p(kLogScale * magnitudes[bin]);
        flux += std::max(0.f, logMagnitude - m_lastLogMagnitudes[bin]);
        m_lastLogMagnitudes[bin] = logMagnitude;
    }

    return flux;
}

/// An onset is the flux rising over its recent average, at most one per kOnsetGapSeconds.
void BeatTracker::FindOnset(float flux, double frameEnd)
{
    const double frameSeconds = static_cast<double>(AudioSpectrum::kHop) / m_sampleRate;
    const float threshold = kThresholdOverAverage * m_fluxAverage + kMinimumFlux;
    const bool above = flux > threshold;
    const bool rising = above && !m_aboveThreshold;
    const double onset = frameEnd - kOnsetDelaySeconds;
    const bool farFromLast = m_onsets.empty() || onset - m_onsets.back() >= kOnsetGapSeconds;

    m_aboveThreshold = above;
    m_fluxAverage += (flux - m_fluxAverage) * SmoothingStep(frameSeconds, kFluxAverageSeconds);

    if (!rising || !farFromLast)
        return;

    const double sinceLast = m_onsets.empty() ? 0.0 : onset - m_onsets.back();
    m_fluxPeak = std::max(flux, m_fluxPeak * (1.f - SmoothingStep(sinceLast, kStrengthSeconds)));
    NoteOnset(onset, flux / m_fluxPeak);
}

void BeatTracker::NoteOnset(double seconds, float strength)
{
    m_onsets.push_back(seconds);
    m_lastStrength = strength;

    if (m_onsets.size() > kOnsetsKept)
        m_onsets.erase(m_onsets.begin());

    if (m_locked)
        PullBeatToward(seconds);
}

/// An onset near a predicted beat moves the beat's time and length part of the way to it; one
/// between beats (an off-beat bass note, say) counts against the lock.
void BeatTracker::PullBeatToward(double onset)
{
    const double beatsFromAnchor = std::round((onset - m_anchor) / m_beatSeconds);
    const double predicted = m_anchor + beatsFromAnchor * m_beatSeconds;
    const double error = onset - predicted;
    const bool onBeat = std::abs(error) < kBeatWindow * m_beatSeconds;

    m_onBeat += ((onBeat ? 1.f : 0.f) - m_onBeat) * kOnBeatStep;

    if (!onBeat)
        return;

    m_anchor += kPhaseGain * error;
    m_beatSeconds = std::clamp(m_beatSeconds + kPeriodGain * error, kShortestBeat, kLongestBeat);
    m_beatStrength = m_lastStrength;
}

/// Hands the frame to BeatDetektor. Unlocked, locks once the onsets fit its tempo; locked, lets go
/// when the music goes quiet or the onsets stop falling on the beats.
void BeatTracker::FollowTempo(std::span<const float> magnitudes, double frameEnd)
{
    m_detektorInput.assign(magnitudes.begin(), magnitudes.end());
    m_detektor->process(static_cast<float>(frameEnd), m_detektorInput);

    if (m_locked)
    {
        MoveAnchorUpTo(frameEnd);

        const bool quiet = frameEnd - m_onsets.back() > kQuietBeats * m_beatSeconds;
        const bool lost = m_onBeat < kLostBelow;

        if (quiet || lost)
            m_locked = false;

        return;
    }

    const double proposed =
        m_detektor->current_bpm; // BeatDetektor's name: it's a beat's length in seconds
    const bool hasProposal = proposed >= kShortestBeat && proposed <= kLongestBeat;

    if (!hasProposal)
        return;

    const auto fitted = OnsetsFitPeriod(proposed);
    const bool heardRecently = !m_onsets.empty() && frameEnd - m_onsets.back() < proposed;

    if (fitted && heardRecently)
        LockOn(*fitted);
}

/// If most gaps between the recent onsets are whole numbers of beats of about `period`, the beat's
/// length those gaps make, averaged; else nullopt.
auto BeatTracker::OnsetsFitPeriod(double period) const -> std::optional<double>
{
    if (m_onsets.size() < kOnsetsKept)
        return std::nullopt;

    double fittedTotal = 0.0;
    int fits = 0;

    for (size_t i = 1; i < m_onsets.size(); ++i)
    {
        const double gap = m_onsets[i] - m_onsets[i - 1];
        const double beats = std::max(1.0, std::round(gap / period));
        const double beatLength = gap / beats;

        if (std::abs(beatLength - period) > kFitTolerance * period)
            continue;

        fittedTotal += beatLength;
        ++fits;
    }

    const double share = static_cast<double>(fits) / static_cast<double>(m_onsets.size() - 1);

    if (share < kFitShare)
        return std::nullopt;

    return fittedTotal / fits;
}

/// Locks on to a beat `period` long, its beats starting from the last onset.
void BeatTracker::LockOn(double period)
{
    m_locked = true;
    m_beatSeconds = std::clamp(period, kShortestBeat, kLongestBeat);
    m_anchor = m_onsets.back();
    m_beatStrength = m_lastStrength;
    m_onBeat = 1.f;
}

/// Keeps the anchor on the latest beat at or before `seconds`, so a change of the beat's length
/// turns the beats about now, not about an old beat.
void BeatTracker::MoveAnchorUpTo(double seconds)
{
    const double beatsSince = std::floor((seconds - m_anchor) / m_beatSeconds);

    if (beatsSince > 0.0)
        m_anchor += beatsSince * m_beatSeconds;
}

} // namespace gv::engine

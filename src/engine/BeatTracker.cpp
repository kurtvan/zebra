// The Beat node's tracker. Onsets (the pulse before it locks) are the kick and bass getting louder:
// log spectral flux below 250 Hz. A few times a second it guesses the tempo from the last few
// seconds of the whole spectrum's flux by autocorrelation (OnsetTempo), which off-beat bass notes
// and syncopation don't fool; it locks once the guesses agree, then keeps its predicted beats on
// where that flux repeats most strongly: on the loud kicks and snares more than the bass.

#include "engine/BeatTracker.hpp"

#include <algorithm>
#include <cmath>

namespace gv::engine {

namespace {

// One octave of tempos (each tempo's double or half is outside it): slower or faster music is
// heard at double or half speed.
constexpr double kSlowestBpm = 88.0;
constexpr double kFastestBpm = 175.0;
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
/// How long after a sound starts its frame's flux is strongest, on average.
constexpr double kFluxDelaySeconds = 0.008;
constexpr size_t kOnsetsKept = 9;

constexpr double kFluxSeconds = 6.0;     //!< How much flux a tempo guess hears.
constexpr double kGuessEvery = 0.25;     //!< Seconds between tempo guesses.
constexpr double kLockConfidence = 0.25; //!< A guess this sure is a steady beat...
constexpr int kSteadyToLock = 4;         //!< ...and this many such guesses in a row lock.
constexpr double kLostConfidence = 0.15; //!< Locked, a guess less sure than this unlocks.
constexpr double kSameTempo = 0.03;      //!< Guesses this near (a share of a beat) agree.
constexpr double kQuietBeats = 8.0;      //!< Beats without an onset before the beat counts as lost.
constexpr double kBeatWindow = 0.15; //!< Of a beat: an onset this near a beat sets its strength.
constexpr double kPhaseGain = 0.5;   //!< How far each guess moves the beats toward what's heard.
constexpr double kPeriodGain = 0.3;  //!< ...and the beat's length toward the guess.

/// A first-order smoother's step toward a new value, for a time constant of `seconds`.
auto SmoothingStep(double elapsedSeconds, double seconds) -> float
{
    return static_cast<float>(1.0 - std::exp(-elapsedSeconds / seconds));
}

/// `seconds` wrapped into -half..half a beat of `beatSeconds`.
auto WrapToBeat(double seconds, double beatSeconds) -> double
{
    return seconds - beatSeconds * std::round(seconds / beatSeconds);
}

/// Whether two beat lengths are the same tempo, give or take kSameTempo.
auto SameTempo(double beatSeconds, double otherSeconds) -> bool
{
    return std::abs(beatSeconds - otherSeconds) < kSameTempo * otherSeconds;
}

} // namespace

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
    const FrameFlux flux = MeasureFlux(magnitudes);

    FindOnset(flux.bassOnset, frameEnd);
    RememberFlux(flux.beat);

    if (frameEnd < m_nextGuessAt)
        return;

    m_nextGuessAt = frameEnd + kGuessEvery;
    FollowTempo(frameEnd);
}

/// How much louder the sound got since the last frame, summed over the bins that got louder: the
/// kick and bass on a log scale, and the whole spectrum on the magnitudes' own.
auto BeatTracker::MeasureFlux(std::span<const float> magnitudes) -> FrameFlux
{
    const double binHz = static_cast<double>(m_sampleRate) / AudioSpectrum::kSize;
    const auto topOnsetBin = static_cast<size_t>(kOnsetTopHz / binHz) + 1;
    FrameFlux flux;

    for (size_t bin = 1; bin < magnitudes.size(); ++bin)
    {
        const float magnitude = magnitudes[bin];
        const float last = m_lastMagnitudes[bin];
        const float logRise = std::log1p(kLogScale * magnitude) - std::log1p(kLogScale * last);
        const bool bass = bin < topOnsetBin;

        flux.bassOnset += bass ? std::max(0.f, logRise) : 0.f;
        flux.beat += std::max(0.f, magnitude - last);
        m_lastMagnitudes[bin] = magnitude;
    }

    return flux;
}

/// An onset is the flux rising over its recent average, at most one per kOnsetGapSeconds.
void BeatTracker::FindOnset(float flux, double frameEnd)
{
    const double frameSeconds = 1.0 / FramesPerSecond();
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

/// Keeps the onset; locked, one near a beat sets the beat's strength.
void BeatTracker::NoteOnset(double seconds, float strength)
{
    m_onsets.push_back(seconds);
    m_lastStrength = strength;

    if (m_onsets.size() > kOnsetsKept)
        m_onsets.erase(m_onsets.begin());

    if (!m_locked)
        return;

    const bool nearBeat =
        std::abs(WrapToBeat(seconds - m_anchor, m_beatSeconds)) < kBeatWindow * m_beatSeconds;

    if (nearBeat)
        m_beatStrength = strength;
}

void BeatTracker::RememberFlux(float flux)
{
    m_flux.push_back(flux);

    const auto kept = static_cast<size_t>(kFluxSeconds * FramesPerSecond());

    while (m_flux.size() > kept)
        m_flux.pop_front();
}

/// Guesses the tempo from the recent flux. Unlocked, locks once a few sure guesses agree; locked,
/// follows the guesses.
void BeatTracker::FollowTempo(double frameEnd)
{
    const std::vector<float> flux(m_flux.begin(), m_flux.end());
    const TempoGuess guess = GuessTempo(flux, FramesPerSecond(), kShortestBeat, kLongestBeat);
    const bool sure = guess.confidence >= kLockConfidence;
    const bool agrees = sure && SameTempo(guess.beatSeconds, m_guess.beatSeconds);

    m_steadyGuesses = agrees ? m_steadyGuesses + 1 : (sure ? 1 : 0);
    m_guess = guess;

    const bool steady = m_steadyGuesses >= kSteadyToLock;
    const bool heardRecently = !m_onsets.empty() && frameEnd - m_onsets.back() < kLongestBeat;

    if (m_locked)
    {
        FollowLockedBeat(guess, steady, frameEnd);
        return;
    }

    if (steady && heardRecently)
        LockOn(guess.beatSeconds, frameEnd);
}

/// Lets go when the music goes quiet or stops repeating; jumps to a new tempo once it's steady;
/// else moves the beat's length and phase part of the way to what's heard.
void BeatTracker::FollowLockedBeat(const TempoGuess& guess, bool steady, double frameEnd)
{
    MoveAnchorUpTo(frameEnd);

    const bool quiet = m_onsets.empty() || frameEnd - m_onsets.back() > kQuietBeats * m_beatSeconds;
    const bool lost = guess.confidence < kLostConfidence;

    if (quiet || lost)
    {
        m_locked = false;
        return;
    }

    const bool sameTempo = SameTempo(guess.beatSeconds, m_beatSeconds);
    const bool steadyNewTempo = !sameTempo && steady;

    if (steadyNewTempo)
        LockOn(guess.beatSeconds, frameEnd);

    if (!sameTempo)
        return;

    m_beatSeconds += kPeriodGain * (guess.beatSeconds - m_beatSeconds);
    NudgeBeatToward(HeardLastBeat(m_beatSeconds, frameEnd));
}

/// Locks on to a beat `beatSeconds` long, on the beats the recent flux is strongest on.
void BeatTracker::LockOn(double beatSeconds, double frameEnd)
{
    m_locked = true;
    m_beatSeconds = std::clamp(beatSeconds, kShortestBeat, kLongestBeat);
    m_anchor = HeardLastBeat(m_beatSeconds, frameEnd);
    m_beatStrength = m_lastStrength;
    m_farGuesses = 0;
}

/// Moves the predicted beats part of the way toward a beat heard at `heardBeat`. Beats heard far
/// from them (an off-beat bass line, for a while louder than the kick) move them only once a few
/// guesses in a row hear them there.
void BeatTracker::NudgeBeatToward(double heardBeat)
{
    const double error = WrapToBeat(heardBeat - m_anchor, m_beatSeconds);
    const bool nearBeat = std::abs(error) < kBeatWindow * m_beatSeconds;

    m_farGuesses = nearBeat ? 0 : m_farGuesses + 1;

    if (nearBeat)
    {
        m_anchor += kPhaseGain * error;
        return;
    }

    const bool heardThereSteadily = m_farGuesses >= kSteadyToLock;

    if (heardThereSteadily)
        m_anchor = heardBeat;
}

/// Keeps the anchor on the latest beat at or before `seconds`, so a change of the beat's length
/// turns the beats about now, not about an old beat.
void BeatTracker::MoveAnchorUpTo(double seconds)
{
    const double beatsSince = std::floor((seconds - m_anchor) / m_beatSeconds);

    if (beatsSince > 0.0)
        m_anchor += beatsSince * m_beatSeconds;
}

auto BeatTracker::FramesPerSecond() const -> double
{
    return static_cast<double>(m_sampleRate) / AudioSpectrum::kHop;
}

/// When the last beat `beatSeconds` long fell in the recent flux, ending at `frameEnd`.
auto BeatTracker::HeardLastBeat(double beatSeconds, double frameEnd) const -> double
{
    const std::vector<float> flux(m_flux.begin(), m_flux.end());
    const double beforeEnd = FindLastBeat(flux, FramesPerSecond(), beatSeconds);

    return frameEnd - kFluxDelaySeconds - beforeEnd;
}

} // namespace gv::engine

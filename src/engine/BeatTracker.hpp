#pragma once

// Follows the beat of the audio wired into a Beat node: its tempo (BeatDetektor, fed from the
// engine's one FFT, AudioSpectrum, and confirmed by the kick's onsets) and where the beats fall
// (onsets, then a steady prediction once locked). Pure (no device, no GL): tested on click tracks.
// SceneAudio keeps one per Beat node.

#include "engine/AudioSpectrum.hpp"

#include <cstdint>
#include <limits>
#include <memory>
#include <optional>
#include <span>
#include <vector>

class BeatDetektor; // BeatDetektor.h, kept out of our headers

namespace gv::engine {

/// Where the beat is at one moment.
struct BeatState {
    /// Following a steady tempo: the beats are predicted. Off (just started, or the music lost its
    /// beat), each beat is an onset as it's heard.
    bool locked{false};
    double bpm{0.0};         //!< The last good tempo, held while unlocked; 0 before any.
    double beatSeconds{0.5}; //!< One beat's length: the tempo's, or 120 BPM's before any.
    double phase{0.0};       //!< 0..1: how far from the last beat to the next.
    /// Since the last beat; infinite before any.
    double secondsSinceBeat{std::numeric_limits<double>::infinity()};
    float strength{1.f}; //!< 0..1: how strong the last beat's onset was, against recent ones.
};

class BeatTracker
{
public:
    BeatTracker();
    ~BeatTracker();
    BeatTracker(BeatTracker&&) noexcept;
    auto operator=(BeatTracker&&) noexcept -> BeatTracker&;

    /// Listens to `stereo` (this tick's interleaved samples at `sampleRate`), the audio after what
    /// it heard before.
    void Listen(std::span<const float> stereo, int sampleRate);

    /// Where the beat is `leadSeconds` after the end of the audio heard. Only a locked beat is
    /// predicted ahead; unlocked, the lead is ignored (an onset can't be heard early).
    auto StateAhead(double leadSeconds) const -> BeatState;

    /// Back to having heard nothing.
    void Reset();

    /// The audio heard so far, in seconds.
    auto SecondsHeard() const -> double
    {
        return m_secondsHeard;
    }

private:
    void ReadFrame(std::span<const float> magnitudes, std::int64_t endSample);
    auto MeasureFlux(std::span<const float> magnitudes) -> float;
    void FindOnset(float flux, double frameEnd);
    void NoteOnset(double seconds, float strength);
    void PullBeatToward(double onset);
    void FollowTempo(std::span<const float> magnitudes, double frameEnd);
    auto OnsetsFitPeriod(double period) const -> std::optional<double>;
    void LockOn(double period);
    void MoveAnchorUpTo(double seconds);

    AudioSpectrum m_spectrum;
    std::unique_ptr<BeatDetektor> m_detektor;
    std::vector<float> m_detektorInput; //!< BeatDetektor wants a mutable vector.
    int m_sampleRate{48000};
    double m_secondsHeard{0.0};

    // Onsets.
    std::vector<float> m_lastLogMagnitudes;
    float m_fluxAverage{0.f};
    float m_fluxPeak{0.f}; //!< The strongest recent onset's flux: strength 1.
    bool m_aboveThreshold{false};
    std::vector<double> m_onsets; //!< The last few onsets' times, oldest first.
    float m_lastStrength{1.f};

    // The beat.
    bool m_locked{false};
    double m_beatSeconds{0.0}; //!< 0: no tempo yet.
    double m_anchor{0.0};      //!< A beat's time, near the latest; locked only.
    float m_beatStrength{1.f};
    float m_onBeat{0.f}; //!< Locked: how many recent onsets fell on a beat, smoothed (0..1).
};

} // namespace gv::engine

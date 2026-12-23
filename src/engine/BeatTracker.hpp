#pragma once

// Follows the beat of the audio wired into a Beat node: its tempo and where the beats fall (each
// onset as heard, then a steady prediction once locked, held when the beat is lost), from the
// engine's one FFT, AudioSpectrum.
// Pure (no device, no GL): tested on click tracks and synthetic music. SceneAudio keeps one per
// Beat node.

#include "engine/AudioSpectrum.hpp"
#include "engine/OnsetTempo.hpp"

#include <cstdint>
#include <deque>
#include <limits>
#include <span>
#include <vector>

namespace gv::engine {

/// Where the beat is at one moment.
struct BeatState {
    /// Following a steady tempo: the beats are predicted. Off before the first lock, each beat is
    /// an onset as it's heard; off after the music lost its beat, the last tempo's beats go on.
    bool locked{false};
    double bpm{0.0};         //!< The last good tempo, held while unlocked; 0 before any.
    double beatSeconds{0.5}; //!< One beat's length: the tempo's, or 120 BPM's before any.
    double phase{0.0};       //!< 0..1: how far from the last beat to the next.
    /// Since the last beat; infinite before any.
    double secondsSinceBeat{std::numeric_limits<double>::infinity()};
    float strength{1.f}; //!< 0..1: how strong the last beat's onset was, against recent ones.
};

/// What the tracker is thinking, for tools/beat_probe.
struct BeatInsight {
    std::vector<double> onsets; //!< The last few onsets' times, oldest first.
    int onsetsHeard{0};         //!< Every onset since Reset.
    TempoGuess guess;           //!< The latest tempo guess.
};

/// How much louder the sound got in one frame.
struct FrameFlux {
    /// The kick and bass, on a log scale (quiet sounds count as much as loud ones): onsets.
    float bassOnset{0.f};
    /// The whole spectrum, on the magnitudes' own scale (the loudest sounds, the kick and snare,
    /// count most): the tempo and the beats' phase.
    float beat{0.f};
};

class BeatTracker
{
public:
    /// Listens to `stereo` (this tick's interleaved samples at `sampleRate`), the audio after what
    /// it heard before.
    void Listen(std::span<const float> stereo, int sampleRate);

    /// Where the beat is `leadSeconds` after the end of the audio heard. Only a locked beat is
    /// predicted ahead; unlocked, the lead is ignored (an onset can't be heard early, and a held
    /// beat is a guess).
    auto StateAhead(double leadSeconds) const -> BeatState;

    /// What it's thinking now.
    auto Inspect() const -> BeatInsight;

    /// Back to having heard nothing.
    void Reset();

    /// The audio heard so far, in seconds.
    auto SecondsHeard() const -> double
    {
        return m_secondsHeard;
    }

private:
    void ReadFrame(std::span<const float> magnitudes, std::int64_t endSample);
    auto MeasureFlux(std::span<const float> magnitudes) -> FrameFlux;
    void FindOnset(float flux, double frameEnd);
    void NoteOnset(double seconds, float strength);
    void RememberFlux(float flux);
    auto PredictBeat(BeatState state, double leadSeconds) const -> BeatState;
    void FollowTempo(double frameEnd);
    auto GuessRecentTempo() const -> TempoGuess;
    void CountSteadyGuesses(const TempoGuess& guess);
    auto SteadyBeat() const -> double;
    void LockWhenSteady(double frameEnd);
    void FollowLockedBeat(const TempoGuess& guess, double frameEnd);
    void LockOn(double beatSeconds, double frameEnd);
    void Relock(double frameEnd);
    void FollowGuess(double beatSeconds, double frameEnd);
    void NudgeBeatToward(double heardBeat);
    void MoveAnchorUpTo(double seconds);
    auto FramesPerSecond() const -> double;
    auto HeardLastBeat(double beatSeconds, double frameEnd) const -> double;

    AudioSpectrum m_spectrum;
    int m_sampleRate{48000};
    double m_secondsHeard{0.0};

    // Onsets: the pulse before it locks, and each beat's strength.
    std::vector<float> m_lastMagnitudes = std::vector<float>(AudioSpectrum::kBins, 0.f);
    float m_fluxAverage{0.f};
    float m_fluxPeak{0.f}; //!< The strongest recent onset's flux: strength 1.
    bool m_aboveThreshold{false};
    std::vector<double> m_onsets; //!< The last few onsets' times, oldest first.
    float m_lastStrength{1.f};
    int m_onsetsHeard{0};

    // The tempo: guessed from the last few seconds of flux, a few times a second.
    std::deque<float> m_flux; //!< One value per frame, oldest first.
    double m_nextGuessAt{0.0};
    TempoGuess m_guess;
    int m_steadyGuesses{0};        //!< How many sure guesses in a row agreed on the tempo...
    double m_steadyBeatTotal{0.0}; //!< ...and their beat lengths, added up.
    int m_unsureGuesses{0};        //!< Locked: how many guesses in a row were unsure.

    // The beat.
    bool m_locked{false};
    double m_beatSeconds{0.0}; //!< 0: no tempo yet.
    double m_anchor{0.0};      //!< A beat's time; near the latest while locked.
    float m_beatStrength{1.f};
    /// How many guesses in a row heard the beat far from where it's predicted.
    int m_farGuesses{0};
};

} // namespace gv::engine

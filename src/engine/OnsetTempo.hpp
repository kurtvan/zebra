#pragma once

// The tempo and the beats' phase from an onset envelope (how much the kick and bass got louder,
// frame by frame), by autocorrelation: what repeats every beat stands out however many off-beat
// notes lie between. BeatTracker's maths. Pure.

#include <span>

namespace gv::engine {

/// The tempo the envelope repeats at most.
struct TempoGuess {
    double beatSeconds{0.0}; //!< 0: no guess (too little or flat audio).
    /// 0..1: how alike the envelope is to itself one, two, three and four beats later. A steady
    /// beat scores well over 0.3; no steady beat, near 0.
    double confidence{0.0};
};

/// The beat length between `shortestBeat` and `longestBeat` (seconds, at most an octave apart) at
/// which `envelope` (frames `framesPerSecond` apart, oldest first) repeats most.
auto GuessTempo(std::span<const float> envelope,
                double framesPerSecond,
                double shortestBeat,
                double longestBeat) -> TempoGuess;

/// How long before the envelope's last frame its last beat fell (0 up to `beatSeconds`): the moment
/// in the beat where, one beat after another, the envelope is strongest.
auto FindLastBeat(std::span<const float> envelope, double framesPerSecond, double beatSeconds)
    -> double;

} // namespace gv::engine

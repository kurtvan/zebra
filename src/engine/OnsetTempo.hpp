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

/// Where a tempo guess looks: beat lengths in seconds, at most an octave apart.
struct TempoSearch {
    double shortestBeat{0.0};
    double longestBeat{0.0};
    /// A beat length to prefer, the last one locked on (0: none): the envelope's peak near it wins
    /// when it repeats nearly as much as at the best one, so a guess doesn't wander to a tempo
    /// that's a simple ratio of it, or a near miss.
    double preferredBeat{0.0};
};

/// The beat length in `search` at which `envelope` (frames `framesPerSecond` apart, oldest first)
/// repeats most.
auto GuessTempo(std::span<const float> envelope, double framesPerSecond, const TempoSearch& search)
    -> TempoGuess;

/// How long before the envelope's last frame its last beat fell (0 up to `beatSeconds`): the moment
/// in the beat where, one beat after another, the envelope is strongest.
auto FindLastBeat(std::span<const float> envelope, double framesPerSecond, double beatSeconds)
    -> double;

} // namespace gv::engine

#pragma once

// A beat's numbers from 0 to 1, from where the beat is (BeatTracker): a pulse that jumps on each beat
// and falls before the next, and the tempo spread over 0..1. Also how early to fire. Pure, tested in
// tests/engine/test_beat_pulse.cpp.

#include "engine/BeatTracker.hpp"

#include <optional>

namespace gv::engine {

/// How the pulse falls after each beat.
enum class PulseShape
{
    Exponential, //!< A sharp hit that dies away.
    Linear,      //!< A straight ramp down.
    Gate,        //!< Holds at full, then drops: good for strobes.
};

struct PulseSettings {
    PulseShape shape{PulseShape::Exponential};
    double decayBeats{0.25};    //!< How long the fall (or the gate) lasts, in beats; at most 1.
    bool followStrength{false}; //!< Jump as high as the beat is strong, not always to 1.
};

constexpr double kDefaultLeadMs = 40.0; //!< The lead while no audio latency is measured.

/// How early to fire, in seconds: the measured audio latency (or kDefaultLeadMs without one), or
/// `ownLeadMs` when it's given.
auto LeadSeconds(std::optional<double> ownLeadMs, std::optional<double> measuredLatencyMs)
    -> double;

/// The pulse `x` of the way through its fall (0 on the beat, 1 when it's over): 1 down to 0.
auto PulseShapeAt(PulseShape shape, double x) -> float;

/// The pulse for `state`: up on the beat, down to 0 within `settings.decayBeats`.
auto PulseValue(const PulseSettings& settings, const BeatState& state) -> float;

/// The tempo, 60..200 BPM spread over 0..1; 0 before any tempo.
auto TempoValue(const BeatState& state) -> float;

} // namespace gv::engine

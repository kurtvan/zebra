#pragma once

// What a Beat node puts out, from where the beat is (BeatTracker): its pulse, phase or tempo, as a
// number from 0 to 1. Pure, tested in tests/engine/test_beat_pulse.cpp.

#include "engine/BeatTracker.hpp"
#include "model/Graph.hpp"

#include <optional>

namespace gv::engine {

constexpr double kDefaultLeadMs = 40.0; //!< A Beat node's lead while no audio latency is measured.

/// How early a Beat node with `params` fires, in seconds: the measured audio latency (or
/// kDefaultLeadMs without one) unless it sets its own.
auto LeadSeconds(const model::BeatParams& params, std::optional<double> measuredLatencyMs)
    -> double;

/// The pulse `x` of the way through its fall (0 on the beat, 1 when it's over): 1 down to 0.
auto PulseShapeAt(model::PulseShape shape, double x) -> float;

/// The Beat node's number for `state`.
auto BeatOutputValue(const model::BeatParams& params, const BeatState& state) -> float;

} // namespace gv::engine

#pragma once

// The LFO's wave, shared by its output (NodeDef::signal) and the plot on its node, so the two never
// disagree. Also how it counts beats of a Beat node's tempo wired in (engine/LfoBeatCounter).

#include "model/nodes/NodeDef.hpp"

#include <iterator>
#include <vector>

namespace gv::model {

/// The beats an LFO counts round to before it starts again from 0: its longest cycle, so every
/// cycle starts on a count of 0.
constexpr double kLfoCountedBeats = 8.0;
static_assert(kLfoBeats[std::size(kLfoBeats) - 1] == kLfoCountedBeats);

/// Whether a Beat's Tempo is wired into the LFO: its cycle is then in beats of that tempo.
auto LfoFollowsTempo(const LfoParams& params) -> bool;
/// Whether a Beat's Phase is wired in with its Tempo: each cycle then starts on a beat.
auto LfoFollowsBeatPhase(const LfoParams& params) -> bool;
/// The beats counted, `counted` last time, put on the beat `phase` (0..1) says: the nearest whole
/// beat before it, plus the phase. So a wrap of the phase since then counts one more beat.
auto LfoBeatsOnPhase(double counted, double phase) -> double;

/// How far into its cycle (0..1, before the phase) the LFO `node` (moved by its wires,
/// ModulatedNode) is: by the tempo wired in, else the clock's beats, else its fallback period.
auto LfoPosition(const Node& node, const SignalInputs& inputs) -> double;
/// The LFO's value at `position` (0..1) into its cycle, the phase applied: its output there.
auto LfoValueAt(const LfoParams& params, double position) -> float;
/// One cycle of the wave, `count` values at positions i / count (LfoValueAt): what the node plots.
auto LfoCurve(const LfoParams& params, int count) -> std::vector<float>;

} // namespace gv::model

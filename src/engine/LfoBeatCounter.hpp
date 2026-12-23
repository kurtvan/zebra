#pragma once

// Counts the beats each LFO with a Beat node's Tempo wired in has run through, so its cycle can
// last several beats: the tempo moves the count on each tick, or the Beat phase wired in puts it on
// the beat. Pure; the engine keeps one per scene and hands the counts to the LFOs in
// SignalInputs::levels. Tested in tests/engine/test_lfo_beat_counter.cpp.

#include "model/Graph.hpp"
#include "model/nodes/NodeDef.hpp"

#include <map>
#include <string>

namespace gv::engine {

class LfoBeatCounter
{
public:
    /// Moves on the count of each LFO in `graph` that follows a tempo, `seconds` after the last
    /// Advance, by its Tempo and Beat phase in `signals` (this tick's Number values). Forgets LFOs
    /// that no longer follow one.
    void Advance(const model::Graph& graph, const model::SignalValues& signals, double seconds);

    /// Adds each counting LFO's beats (0..8) to `levels`, under SignalKey(id,
    /// kLfoCountedBeatsLevel).
    void AddLevelsTo(std::map<std::string, float>& levels) const;

private:
    std::map<std::string, double> m_beats; //!< By LFO node id: the beats counted, 0..8.
};

} // namespace gv::engine

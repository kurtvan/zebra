// What the Engine's files (Engine*.cpp) share: the log category, which preset entries can be
// prepared and where the MIDI clock is. Internal to the Engine: only src/engine/Engine*.cpp
// include it.

#pragma once

#include "common/Profiler.hpp"
#include "engine/BeatGrid.hpp"
#include "model/Performance.hpp"

namespace gv::engine {

inline constexpr const char* kLogCategory = "engine";

/// The preset entries of `scene` that can be prepared: a file chosen, and every file they draw
/// from found.
inline auto UsableEntry(const model::Scene& scene, size_t entry) -> bool
{
    const bool inScene = entry < scene.entries.size();

    return inScene && !scene.entries[entry].path.empty() && !scene.Missing(entry);
}

/// The MIDI clock's pulses so far: the song position when it's known, else every pulse counted.
inline auto SongPulses(const ClockInput& clock) -> long long
{
    return clock.positionKnown ? clock.songPulses : clock.totalPulses;
}

} // namespace gv::engine

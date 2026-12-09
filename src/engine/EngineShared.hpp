// What the Engine's files (Engine*.cpp) share: the log category and which preset entries can be
// prepared. Internal to the Engine: nothing outside src/engine/Engine*.cpp includes it.

#pragma once

#include "model/Performance.hpp"

namespace gv::engine {

inline constexpr const char* kLogCategory = "engine";

/// The preset entries of `scene` that can be prepared: a file chosen, and every file they draw from found.
inline auto UsableEntry(const model::Scene& scene, size_t entry) -> bool
{
    return entry < scene.entries.size() && !scene.entries[entry].path.empty() && !scene.Missing(entry);
}

} // namespace gv::engine

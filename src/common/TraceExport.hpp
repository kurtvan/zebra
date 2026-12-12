// Writes the profiler's tracks as a Chrome trace (JSON), the format ui.perfetto.dev opens:
// one process for the CPU threads and one for the GPU contexts, one named track each.

#pragma once

#include "common/Profiler.hpp"

#include <cstdint>
#include <filesystem>
#include <ostream>
#include <string>
#include <vector>

namespace gv::profiler {

/// Writes `tracks` as a Chrome trace. Times count from `originNs` (the trace's start).
void WriteChromeTrace(const std::vector<TrackSnapshot>& tracks,
                      std::uint64_t originNs,
                      std::ostream& out);

/// Writes what the current or last trace recorded to `file`. Returns an error for the artist,
/// or an empty string when it was saved.
auto SaveTrace(const std::filesystem::path& file) -> std::string;

} // namespace gv::profiler

// The Linux side of the metrics: no cheap per-thread CPU time here yet, so the thread list is empty,
// and GPU use is unknown. The pure per-name CPU sums live in metrics/CpuByThreadName.cpp.

#include "common/metrics/SystemStats.hpp"

#include <optional>
#include <vector>

namespace gv::metrics {

auto ReadThreadTimes() -> std::vector<ThreadTime>
{
    return {}; // Linux has no cheap per-thread CPU time here yet.
}

auto ReadGpuPercent() -> std::optional<double>
{
    return std::nullopt; // Unknown on Linux for now.
}

} // namespace gv::metrics
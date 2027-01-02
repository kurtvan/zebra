// The metrics that read the process: CPU time per thread (by the names profiler::NameThisThread gives
// our threads), overall GPU use, and the pure per-name CPU sums. The system-specific readings live in
// each system's folder (macos/, windows/, linux/); CpuByThreadName is the pure part, tested in
// tests/common/test_metrics.cpp.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gv::metrics {

/// One thread's CPU time so far.
struct ThreadTime {
    uint64_t id{0};   //!< The system-wide thread id.
    std::string name; //!< Empty when the thread has none.
    double cpuSeconds{0.0};
};

/// Every thread of this process now. Cheap (microseconds); never blocks.
auto ReadThreadTimes() -> std::vector<ThreadTime>;

/// Overall GPU use, 0–100, as Activity Monitor's GPU History shows it. Empty when unknown.
auto ReadGpuPercent() -> std::optional<double>;

/// A name's share of one CPU core over a window.
struct ThreadCpu {
    std::string name;
    double percent{0.0};
};

/// CPU use by thread name between two readings `seconds` apart, busiest first. Threads sharing a
/// name add up; unnamed ones count as "unnamed"; a thread new since `before` counts all its time.
auto CpuByThreadName(const std::vector<ThreadTime>& before,
                     const std::vector<ThreadTime>& after,
                     double seconds) -> std::vector<ThreadCpu>;

} // namespace gv::metrics

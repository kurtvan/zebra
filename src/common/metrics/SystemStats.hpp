// What macOS tells the metrics about the process: CPU time per thread (Mach thread_info), overall
// GPU use (IOKit's IOAccelerator statistics) and naming our threads so the numbers say whose
// they are. CpuByThreadName is the pure part, tested in tests/common/test_metrics.cpp.

#pragma once

#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace gv::metrics {

/// Names the calling thread, as the perf line and Instruments show it ("lane 0").
void NameThisThread(const std::string& name);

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

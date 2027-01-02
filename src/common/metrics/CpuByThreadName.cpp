// The pure part of the metrics: CPU use by thread name between two readings of thread times. No
// system calls, so every system runs the same code (tests/common/test_metrics.cpp). P1.4 moved it
// out of the Mac's SystemStats.cpp so the common library builds everywhere.

#include "common/metrics/SystemStats.hpp"

#include <algorithm>
#include <map>

namespace gv::metrics {

auto CpuByThreadName(const std::vector<ThreadTime>& before,
                     const std::vector<ThreadTime>& after,
                     double seconds) -> std::vector<ThreadCpu>
{
    if (seconds <= 0.0)
        return {};

    std::map<uint64_t, double> earlier;
    for (const auto& thread : before)
        earlier[thread.id] = thread.cpuSeconds;

    std::map<std::string, double> byName;
    for (const auto& thread : after)
    {
        const auto previous = earlier.find(thread.id);
        const double start = previous != earlier.end() ? previous->second : 0.0;
        const std::string name = thread.name.empty() ? "unnamed" : thread.name;

        byName[name] += std::max(0.0, thread.cpuSeconds - start);
    }

    std::vector<ThreadCpu> cpu;
    for (const auto& [name, cpuSeconds] : byName)
        cpu.push_back({name, 100.0 * cpuSeconds / seconds});

    std::sort(cpu.begin(), cpu.end(),
              [](const ThreadCpu& a, const ThreadCpu& b) { return a.percent > b.percent; });
    return cpu;
}

} // namespace gv::metrics
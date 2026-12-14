// One window's metrics (a second for the metrics file, five for the log's perf line), built from
// the counters' readings, and its two text forms: the greppable perf line and one JSON line.
// Pure, tested in tests/common/test_metrics.cpp; tools/perf_report reads the JSON lines.

#pragma once

#include "common/metrics/FrameStats.hpp"
#include "common/metrics/Metrics.hpp"
#include "common/metrics/SystemStats.hpp"

#include <optional>
#include <string>
#include <vector>

namespace gv::metrics {

struct MetricsSample {
    double atSeconds{0.0};     //!< Since the sampler started, at the end of the window.
    double windowSeconds{0.0}; //!< How long the window was.
    std::vector<FrameSummary> frames;
    std::vector<LatencySummary> latencies;       //!< Only those measured in the window.
    std::array<long long, kEventKinds> events{}; //!< Counted over the window.
    std::optional<double> gpuPercent;
    std::vector<GaugeReading> gauges; //!< GPU ms and cache sizes.
    std::vector<ThreadCpu> threads;   //!< Busiest first.
    double memoryMb{0.0};
    std::array<long long, kGlObjectKinds> liveGlObjects{};
    double engineSyncsPerSecond{0.0};
    std::vector<NodeCostReading> costliestNodes; //!< The live scene's, costliest first.
};

/// What the system was doing over the window, besides our own counters.
struct SystemReading {
    std::optional<double> gpuPercent;
    std::vector<ThreadCpu> threads;
    double memoryMb{0.0};
};

/// The GPU readings taken each second of a window; the perf line shows their mean, so it agrees
/// with the metrics file's rows (one reading a second) that tools/perf_report averages.
struct GpuAverage {
    double sum{0.0};
    int count{0};

    void Add(std::optional<double> percent);
    auto Mean() const -> std::optional<double>;
};

/// Builds a window's sample from the counters read over it.
auto BuildSample(const Readings& readings,
                 SystemReading system,
                 double atSeconds,
                 double windowSeconds) -> MetricsSample;

/// The perf line, e.g. "perf: editor 58 fps p95 21 ms worst 40 ms (12 over 16.7) · lanes 0:60
/// 1:0 · latency input 30/45 ms modulation 40/52 ms … · missed refreshes busy 0 swap 3 wake 0
/// · output frames repeated 2 skipped 0 · gpu 41% editor 3.1 ms lane 0 4.2 ms · cpu editor 62%
/// lane 0 30% · mem 812 MB · gl programs 41 textures 120 … · caches lane 0 shaders 4 · syncs
/// 0/s · nodes Scene 1: Raymarch 3.2 ms, …". Latencies are p50/p95.
auto FormatPerfLine(const MetricsSample& sample) -> std::string;

/// The same sample as one line of JSON, every metric (tools/perf_report reads it).
auto FormatJsonLine(const MetricsSample& sample) -> std::string;

} // namespace gv::metrics

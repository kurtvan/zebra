// perf_report's logic: reads a --perf-metrics file (one JSON line a second, written by
// common/metrics/MetricsSampler) and writes a short text summary with growth flagged; with a
// --perf-trace file (common/TraceExport), also the stages that took the most time. Pure,
// tested in tests/tools/test_perf_report.cpp; main.cpp is the command line.

#pragma once

#include <nlohmann/json.hpp>

#include <istream>
#include <ostream>
#include <string>
#include <vector>

namespace gv::perf {

using Sample = nlohmann::json;

/// When a series counts as growing: its last minute's average is above its first minute's by
/// at least `minRise` and by at least `minFraction` of where it started.
struct GrowthRule {
    double minRise{1.0};
    double minFraction{0.0};
};

/// A series' first minute against its last.
struct Trend {
    std::string name;
    double first{0.0}; //!< The first window's average.
    double last{0.0};  //!< The last window's average.
    bool growing{false};
};

/// Compares the first and last minutes of `series` (one value a second), or its first and last
/// thirds when it's shorter than three minutes.
auto MeasureTrend(std::string name, const std::vector<double>& series, GrowthRule rule) -> Trend;

/// How fast `series` (one value a second) rises, in units a minute: the slope of the straight
/// line closest to it (least squares). 0 for fewer than two values.
auto RisePerMinute(const std::vector<double>& series) -> double;

/// The samples of a metrics file, skipping lines that aren't JSON objects.
auto ReadSamples(std::istream& in) -> std::vector<Sample>;

/// The summary: frames per window, latencies to the screen, missed refreshes, GPU, CPU per
/// thread, the costliest nodes, trends and engine syncs.
void WriteReport(const std::vector<Sample>& samples, std::ostream& out);

/// The stages of a Chrome trace that took the most time in all, by zone name: total ms, how
/// many times, and the average. A stage's time includes the stages inside it.
void WriteTopStages(const nlohmann::json& trace, std::ostream& out);

} // namespace gv::perf

// Frame-time maths for the metrics: percentiles, one stream's summary over a window (fps, p50,
// p95, worst, slow frames, busy share) and one latency's (p50, p95, worst). Pure, tested in tests/common/test_metrics.cpp.

#pragma once

#include "common/metrics/Metrics.hpp"

#include <string>
#include <vector>

namespace gv::metrics {

/// Frames count as slow past 16.7 and 33.3 ms plus this much, so a paced 60 fps frame that
/// arrives a fraction late (display timing jitter) isn't counted.
constexpr float kJitterMs = 2.f;
constexpr float kOneFrameAt60Ms = 1000.f / 60.f;  //!< 16.7 ms.
constexpr float kTwoFramesAt60Ms = 2000.f / 60.f; //!< 33.3 ms.

/// One stream's frames over a window.
struct FrameSummary {
    std::string name;
    int frames{0};
    double fps{0.0};
    double averageMs{0.0};
    double p50Ms{0.0};
    double p95Ms{0.0};
    double worstMs{0.0};
    int over16Ms{0};         //!< Frames over 16.7 ms (+ jitter): they missed a 60 Hz refresh.
    int over33Ms{0};         //!< Frames over 33.3 ms (+ jitter): they missed two.
    double busyPercent{0.0}; //!< Share of the time spent working rather than waiting.
};

/// One latency over a window, e.g. input to screen.
struct LatencySummary {
    std::string name;
    int count{0};
    double p50Ms{0.0};
    double p95Ms{0.0};
    double worstMs{0.0};
};

/// The value `fraction` (0–1) of the way through `values` once sorted, by nearest rank. 0 when
/// empty.
auto Percentile(std::vector<float> values, double fraction) -> double;

/// Summarises one stream's frames over a window `seconds` long.
auto SummariseFrames(const FrameSamples& samples, double seconds) -> FrameSummary;

/// Summarises one latency's measurements over a window.
auto SummariseLatency(const LatencySamples& samples) -> LatencySummary;

} // namespace gv::metrics

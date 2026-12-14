// Frame-time maths for the metrics: percentiles, and a stream's or a latency's summary over a
// window.

#include "common/metrics/FrameStats.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace gv::metrics {

auto Percentile(std::vector<float> values, double fraction) -> double
{
    if (values.empty())
        return 0.0;

    const double rank = std::ceil(fraction * static_cast<double>(values.size()));
    const size_t index = std::clamp<size_t>(static_cast<size_t>(rank), 1, values.size()) - 1;

    std::nth_element(values.begin(), values.begin() + static_cast<long>(index), values.end());
    return values[index];
}

auto SummariseFrames(const FrameSamples& samples, double seconds) -> FrameSummary
{
    FrameSummary summary;
    summary.name = samples.name;

    const auto& intervals = samples.intervalsMs;
    summary.frames = static_cast<int>(intervals.size());

    if (intervals.empty() || seconds <= 0.0)
        return summary;

    const double totalMs = std::accumulate(intervals.begin(), intervals.end(), 0.0);
    const double busyMs = std::accumulate(samples.busyMs.begin(), samples.busyMs.end(), 0.0);
    const auto over = [&](float limitMs) {
        return static_cast<int>(std::count_if(intervals.begin(), intervals.end(),
                                              [&](float ms) { return ms > limitMs; }));
    };

    summary.fps = summary.frames / seconds;
    summary.averageMs = totalMs / summary.frames;
    summary.p50Ms = Percentile(intervals, 0.5);
    summary.p95Ms = Percentile(intervals, 0.95);
    summary.worstMs = *std::max_element(intervals.begin(), intervals.end());
    summary.over16Ms = over(kOneFrameAt60Ms + kJitterMs);
    summary.over33Ms = over(kTwoFramesAt60Ms + kJitterMs);
    summary.busyPercent = totalMs > 0.0 ? 100.0 * busyMs / totalMs : 0.0;
    return summary;
}

auto SummariseLatency(const LatencySamples& samples) -> LatencySummary
{
    LatencySummary summary;
    summary.name = samples.name;
    summary.count = static_cast<int>(samples.ms.size());

    if (samples.ms.empty())
        return summary;

    summary.p50Ms = Percentile(samples.ms, 0.5);
    summary.p95Ms = Percentile(samples.ms, 0.95);
    summary.worstMs = *std::max_element(samples.ms.begin(), samples.ms.end());
    return summary;
}

} // namespace gv::metrics

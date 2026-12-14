// Builds a window's metrics sample and writes it as the perf line or as one JSON line.

#include "common/metrics/MetricsSample.hpp"

#include <algorithm>
#include <cstdio>

namespace gv::metrics {

namespace {

constexpr size_t kThreadsOnPerfLine = 4;
constexpr size_t kNodesReported = 5;

/// printf into a std::string.
template<typename... Args>
auto Format(const char* format, Args... args) -> std::string
{
    char buffer[256];
    std::snprintf(buffer, sizeof(buffer), format, args...);
    return buffer;
}

/// `text` as a quoted JSON string.
auto JsonString(const std::string& text) -> std::string
{
    std::string quoted = "\"";

    for (const char c : text)
    {
        const bool escaped = c == '"' || c == '\\';
        const bool control = static_cast<unsigned char>(c) < 0x20;

        if (escaped)
            quoted += '\\';

        quoted += control ? std::string(" ") : std::string(1, c);
    }

    return quoted + "\"";
}

auto PerfLineFrames(const FrameSummary& frames) -> std::string
{
    const bool outputIsOff = frames.frames == 0 && frames.name == "output";

    if (outputIsOff)
        return "output off";

    if (frames.frames == 0)
        return frames.name + " 0 fps";

    return Format("%s %.0f fps p95 %.0f ms worst %.0f ms (%d over 33) busy %.0f%%",
                  frames.name.c_str(), frames.fps, frames.p95Ms, frames.worstMs, frames.over33Ms,
                  frames.busyPercent);
}

auto EventCount(const MetricsSample& sample, Event event) -> long long
{
    return sample.events[static_cast<size_t>(event)];
}

/// "latency input 30/45 ms modulation 40/52 ms": p50/p95 of each latency measured.
auto PerfLineLatency(const MetricsSample& sample) -> std::string
{
    std::string line = "latency";

    for (const auto& latency : sample.latencies)
    {
        line += Format(" %s %.0f/%.0f ms", latency.name.c_str(), latency.p50Ms, latency.p95Ms);
    }

    return line;
}

/// Why the editor missed refreshes, and how the output showed the lanes' frames.
auto PerfLinePacing(const MetricsSample& sample) -> std::string
{
    const std::string missed = Format("missed refreshes busy %lld swap %lld wake %lld",
                                      EventCount(sample, Event::RefreshMissedBusy),
                                      EventCount(sample, Event::RefreshMissedSwap),
                                      EventCount(sample, Event::RefreshMissedWake));

    const std::string output = Format("output frames repeated %lld skipped %lld",
                                      EventCount(sample, Event::OutputFrameRepeated),
                                      EventCount(sample, Event::OutputFrameSkipped));

    return missed + " · " + output;
}

auto PerfLineGpu(const MetricsSample& sample) -> std::string
{
    std::string line = sample.gpuPercent ? Format("gpu %.0f%%", *sample.gpuPercent) : "gpu ?%";

    for (const auto& gauge : sample.gauges)
    {
        if (gauge.kind == GaugeKind::GpuMs)
            line += Format(" %s %.1f ms", gauge.name.c_str(), gauge.value);
    }

    return line;
}

auto PerfLineCpu(const MetricsSample& sample) -> std::string
{
    std::string line = "cpu";
    const size_t shown = std::min(kThreadsOnPerfLine, sample.threads.size());

    for (size_t i = 0; i < shown; ++i)
        line += Format(" %s %.0f%%", sample.threads[i].name.c_str(), sample.threads[i].percent);

    return line;
}

auto PerfLineGl(const MetricsSample& sample) -> std::string
{
    std::string line = "gl";

    for (size_t i = 0; i < kGlObjectKinds; ++i)
    {
        line += Format(" %s %lld", GlObjectName(static_cast<GlObject>(i)), sample.liveGlObjects[i]);
    }

    return line;
}

auto PerfLineCaches(const MetricsSample& sample) -> std::string
{
    std::string line = "caches";

    for (const auto& gauge : sample.gauges)
    {
        if (gauge.kind == GaugeKind::CacheSize)
            line += Format(" %s %.0f", gauge.name.c_str(), gauge.value);
    }

    return line;
}

auto PerfLineNodes(const MetricsSample& sample) -> std::string
{
    std::string line = "nodes";

    for (size_t i = 0; i < sample.costliestNodes.size(); ++i)
    {
        const auto& node = sample.costliestNodes[i];
        line += Format("%s %s %.1f ms", i > 0 ? "," : "", node.name.c_str(), node.ms);
    }

    return line;
}

auto JsonFrames(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (const auto& f : sample.frames)
    {
        json += json.size() > 1 ? "," : "";
        json += JsonString(f.name);
        json += Format(":{\"frames\":%d,\"fps\":%.2f,\"avg_ms\":%.2f,\"p50_ms\":%.2f,"
                       "\"p95_ms\":%.2f,\"worst_ms\":%.2f,\"over_16ms\":%d,\"over_33ms\":%d,"
                       "\"busy_pct\":%.1f}",
                       f.frames, f.fps, f.averageMs, f.p50Ms, f.p95Ms, f.worstMs, f.over16Ms,
                       f.over33Ms, f.busyPercent);
    }

    return json + "}";
}

auto JsonLatencies(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (const auto& latency : sample.latencies)
    {
        json += json.size() > 1 ? "," : "";
        json += JsonString(latency.name);
        json += Format(":{\"count\":%d,\"p50_ms\":%.2f,\"p95_ms\":%.2f,\"worst_ms\":%.2f}",
                       latency.count, latency.p50Ms, latency.p95Ms, latency.worstMs);
    }

    return json + "}";
}

auto JsonEvents(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (size_t i = 0; i < kEventKinds; ++i)
    {
        json += i > 0 ? "," : "";
        json += Format("\"%s\":%lld", EventName(static_cast<Event>(i)), sample.events[i]);
    }

    return json + "}";
}

auto JsonGauges(const MetricsSample& sample, GaugeKind kind) -> std::string
{
    std::string json = "{";

    for (const auto& gauge : sample.gauges)
    {
        if (gauge.kind != kind)
            continue;

        json += json.size() > 1 ? "," : "";
        json += JsonString(gauge.name) + Format(":%.3f", gauge.value);
    }

    return json + "}";
}

auto JsonThreads(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (const auto& thread : sample.threads)
    {
        json += json.size() > 1 ? "," : "";
        json += JsonString(thread.name) + Format(":%.1f", thread.percent);
    }

    return json + "}";
}

auto JsonNodes(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (const auto& node : sample.costliestNodes)
    {
        json += json.size() > 1 ? "," : "";
        json += JsonString(node.name) + Format(":%.3f", node.ms);
    }

    return json + "}";
}

auto JsonGl(const MetricsSample& sample) -> std::string
{
    std::string json = "{";

    for (size_t i = 0; i < kGlObjectKinds; ++i)
    {
        json += i > 0 ? "," : "";
        json +=
            Format("\"%s\":%lld", GlObjectName(static_cast<GlObject>(i)), sample.liveGlObjects[i]);
    }

    return json + "}";
}

} // namespace

void GpuAverage::Add(std::optional<double> percent)
{
    if (!percent)
        return;

    sum += *percent;
    ++count;
}

auto GpuAverage::Mean() const -> std::optional<double>
{
    if (count == 0)
        return std::nullopt;

    return sum / count;
}

auto BuildSample(const Readings& readings,
                 SystemReading system,
                 double atSeconds,
                 double windowSeconds) -> MetricsSample
{
    MetricsSample sample;
    sample.atSeconds = atSeconds;
    sample.windowSeconds = windowSeconds;

    for (const auto& frames : readings.frames)
        sample.frames.push_back(SummariseFrames(frames, windowSeconds));

    for (const auto& latency : readings.latencies)
    {
        if (!latency.ms.empty())
            sample.latencies.push_back(SummariseLatency(latency));
    }

    sample.events = readings.events;

    const auto syncs = readings.events[static_cast<size_t>(Event::EngineSync)];
    sample.engineSyncsPerSecond = windowSeconds > 0.0 ? syncs / windowSeconds : 0.0;
    sample.gauges = readings.gauges;
    sample.liveGlObjects = readings.liveGlObjects;
    sample.gpuPercent = system.gpuPercent;
    sample.threads = std::move(system.threads);
    sample.memoryMb = system.memoryMb;
    sample.costliestNodes = readings.costliestNodes;

    if (sample.costliestNodes.size() > kNodesReported)
        sample.costliestNodes.resize(kNodesReported);

    return sample;
}

auto FormatPerfLine(const MetricsSample& sample) -> std::string
{
    std::string line = "perf:";

    for (const auto& frames : sample.frames)
        line += " " + PerfLineFrames(frames) + " ·";

    if (!sample.latencies.empty())
        line += " " + PerfLineLatency(sample) + " ·";

    line += " " + PerfLinePacing(sample) + " ·";
    line += " " + PerfLineGpu(sample) + " · " + PerfLineCpu(sample);
    line += Format(" · mem %.0f MB · ", sample.memoryMb) + PerfLineGl(sample);
    line += " · " + PerfLineCaches(sample);
    line += Format(" · syncs %.1f/s", sample.engineSyncsPerSecond);

    if (!sample.costliestNodes.empty())
        line += " · " + PerfLineNodes(sample);

    return line;
}

auto FormatJsonLine(const MetricsSample& sample) -> std::string
{
    std::string json = Format("{\"t\":%.2f,\"window_s\":%.2f,\"mem_mb\":%.1f,", sample.atSeconds,
                              sample.windowSeconds, sample.memoryMb);

    json += sample.gpuPercent ? Format("\"gpu_pct\":%.1f,", *sample.gpuPercent) : "";
    json += Format("\"syncs_per_s\":%.2f,", sample.engineSyncsPerSecond);
    json += "\"frames\":" + JsonFrames(sample);
    json += ",\"latency\":" + JsonLatencies(sample);
    json += ",\"events\":" + JsonEvents(sample);
    json += ",\"gpu_ms\":" + JsonGauges(sample, GaugeKind::GpuMs);
    json += ",\"caches\":" + JsonGauges(sample, GaugeKind::CacheSize);
    json += ",\"cpu_pct\":" + JsonThreads(sample);
    json += ",\"gl\":" + JsonGl(sample);
    json += ",\"nodes_ms\":" + JsonNodes(sample);
    return json + "}";
}

} // namespace gv::metrics

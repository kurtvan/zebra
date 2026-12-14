// perf_report's summary of a metrics file: frames per window, GPU, CPU per thread, the trends of
// memory, GL objects and caches (first minute against last, growth flagged) and engine syncs.

#include "PerfReport.hpp"

#include <algorithm>
#include <cstdio>
#include <map>
#include <numeric>
#include <set>

namespace gv::perf {

namespace {

constexpr size_t kTrendWindow = 60; //!< A minute of one-a-second samples.
constexpr size_t kTopThreads = 6;
constexpr size_t kTopStages = 10;
constexpr size_t kTopNodes = 5;
/// Trends leave out the first seconds of a run long enough to spare them: loading the show
/// isn't a leak.
constexpr size_t kStartupSeconds = 20;
constexpr size_t kLongEnoughToSkipStartup = 90;
constexpr double kSyncsWorthFlagging = 1.0; //!< Per second, on average.
constexpr GrowthRule kMemoryRule{10.0, 0.03};
constexpr GrowthRule kCountRule{2.0, 0.05};

/// printf into a std::string.
template<typename... Args>
auto Format(const char* format, Args... args) -> std::string
{
    char buffer[512];
    std::snprintf(buffer, sizeof(buffer), format, args...);
    return buffer;
}

auto Average(const std::vector<double>& values) -> double
{
    if (values.empty())
        return 0.0;

    return std::accumulate(values.begin(), values.end(), 0.0) / static_cast<double>(values.size());
}

auto Largest(const std::vector<double>& values) -> double
{
    return values.empty() ? 0.0 : *std::max_element(values.begin(), values.end());
}

auto Lowest(const std::vector<double>& values) -> double
{
    return values.empty() ? 0.0 : *std::min_element(values.begin(), values.end());
}

/// A number from `sample[section][key]`, or 0 when it isn't there.
auto NumberAt(const Sample& sample, const std::string& section, const std::string& key) -> double
{
    const auto part = sample.find(section);
    const bool found = part != sample.end() && part->is_object() && part->contains(key);

    if (!found || !(*part)[key].is_number())
        return 0.0;

    return (*part)[key].get<double>();
}

/// `sample[section][key]` from every sample: a series, one value a second.
auto SeriesOf(const std::vector<Sample>& samples,
              const std::string& section,
              const std::string& key) -> std::vector<double>
{
    std::vector<double> series;

    for (const auto& sample : samples)
        series.push_back(NumberAt(sample, section, key));

    return series;
}

/// A top-level number from every sample.
auto SeriesOf(const std::vector<Sample>& samples, const std::string& key) -> std::vector<double>
{
    std::vector<double> series;

    for (const auto& sample : samples)
        series.push_back(sample.value(key, 0.0));

    return series;
}

/// Every key any sample has in `section`, in order.
auto KeysOf(const std::vector<Sample>& samples, const std::string& section) -> std::set<std::string>
{
    std::set<std::string> keys;

    for (const auto& sample : samples)
    {
        const auto part = sample.find(section);

        if (part == sample.end() || !part->is_object())
            continue;

        for (const auto& [key, value] : part->items())
            keys.insert(key);
    }

    return keys;
}

/// One frame stream's whole run, from its per-second summaries.
struct FrameTotals {
    double frames{0.0};
    double seconds{0.0};
    std::vector<double> fpsBySecond; //!< Of the seconds with frames.
    std::vector<double> p95BySecond;
    double worstMs{0.0};
    double over16{0.0};
    double over33{0.0};
    std::vector<double> busyBySecond;
};

auto TotalFrames(const std::vector<Sample>& samples, const std::string& stream) -> FrameTotals
{
    FrameTotals totals;

    for (const auto& sample : samples)
    {
        const auto& frames = sample.value("frames", Sample::object());
        const auto& one = frames.value(stream, Sample::object());
        const double count = one.value("frames", 0.0);

        totals.frames += count;
        totals.seconds += sample.value("window_s", 1.0);
        totals.worstMs = std::max(totals.worstMs, one.value("worst_ms", 0.0));
        totals.over16 += one.value("over_16ms", 0.0);
        totals.over33 += one.value("over_33ms", 0.0);

        if (count > 0)
        {
            totals.fpsBySecond.push_back(one.value("fps", 0.0));
            totals.p95BySecond.push_back(one.value("p95_ms", 0.0));
            totals.busyBySecond.push_back(one.value("busy_pct", 0.0));
        }
    }

    return totals;
}

auto Median(std::vector<double> values) -> double
{
    if (values.empty())
        return 0.0;

    std::sort(values.begin(), values.end());
    return values[values.size() / 2];
}

void WriteFrameRow(const std::string& stream, const FrameTotals& totals, std::ostream& out)
{
    out << Format("  %-12s %6.1f %8.1f %8.1f %9.1f %9.0f %7.0f %4.0f%%\n", stream.c_str(),
                  totals.frames / totals.seconds, Lowest(totals.fpsBySecond),
                  Median(totals.p95BySecond), totals.worstMs, totals.over16, totals.over33,
                  Average(totals.busyBySecond));
}

/// Flags an editor window slower than the lanes feeding it: the main thread is the bottleneck.
void WriteEditorAgainstLanes(double editorFps, double lanesFps, std::ostream& out)
{
    const bool editorBehind = editorFps > 0.0 && editorFps < 0.9 * lanesFps;

    if (!editorBehind)
        return;

    out << Format("  FLAGGED: the editor shows %.0f fps while the lanes draw %.0f: the main "
                  "thread is the bottleneck, not the lanes\n",
                  editorFps, lanesFps);
}

/// Every stream that drew frames: average fps, its slowest second, its usual p95, the worst
/// frame and the slow ones. The lanes' fps add up to what the engine drew.
void WriteFrames(const std::vector<Sample>& samples, std::ostream& out)
{
    double editorFps = 0.0;
    double lanesFps = 0.0;

    out << "frames            fps  slowest  p95 ms  worst ms  >16.7 ms  >33 ms  busy\n";

    for (const auto& stream : KeysOf(samples, "frames"))
    {
        const FrameTotals totals = TotalFrames(samples, stream);

        if (totals.frames == 0)
            continue;

        const double fps = totals.frames / totals.seconds;
        editorFps = stream == "editor" ? fps : editorFps;
        lanesFps += stream.starts_with("lane") ? fps : 0.0;
        WriteFrameRow(stream, totals, out);
    }

    WriteEditorAgainstLanes(editorFps, lanesFps, out);
}

void WriteGpu(const std::vector<Sample>& samples, std::ostream& out)
{
    const auto percent = SeriesOf(samples, "gpu_pct");
    out << Format("gpu: %.0f%% average, %.0f%% at most", Average(percent), Largest(percent));

    for (const auto& name : KeysOf(samples, "gpu_ms"))
    {
        const auto ms = SeriesOf(samples, "gpu_ms", name);

        if (Largest(ms) > 0.0)
            out << Format("; %s %.1f ms (max %.1f)", name.c_str(), Average(ms), Largest(ms));
    }

    out << "\n";
}

void WriteCpu(const std::vector<Sample>& samples, std::ostream& out)
{
    std::vector<std::pair<double, std::string>> threads;

    for (const auto& name : KeysOf(samples, "cpu_pct"))
        threads.emplace_back(Average(SeriesOf(samples, "cpu_pct", name)), name);

    std::sort(threads.rbegin(), threads.rend());
    threads.resize(std::min(threads.size(), kTopThreads));
    out << "cpu (average of one core):";

    for (size_t i = 0; i < threads.size(); ++i)
    {
        const char* separator = i + 1 < threads.size() ? "," : "";
        out << Format(" %s %.0f%%%s", threads[i].second.c_str(), threads[i].first, separator);
    }

    out << "\n";
}

/// The average of `series` over the seconds it was measured (above 0).
auto AverageWhileMeasured(const std::vector<double>& series) -> double
{
    std::vector<double> measured;

    for (const double value : series)
    {
        if (value > 0.0)
            measured.push_back(value);
    }

    return Average(measured);
}

/// The costliest nodes of the live scenes, by their average while live.
void WriteNodes(const std::vector<Sample>& samples, std::ostream& out)
{
    std::vector<std::pair<double, std::string>> nodes;

    for (const auto& name : KeysOf(samples, "nodes_ms"))
        nodes.emplace_back(AverageWhileMeasured(SeriesOf(samples, "nodes_ms", name)), name);

    if (nodes.empty())
        return;

    std::sort(nodes.rbegin(), nodes.rend());
    nodes.resize(std::min(nodes.size(), kTopNodes));
    out << "costliest nodes (ms a frame while live):";

    for (size_t i = 0; i < nodes.size(); ++i)
    {
        const char* separator = i + 1 < nodes.size() ? "," : "";
        out << Format(" %s %.1f%s", nodes[i].second.c_str(), nodes[i].first, separator);
    }

    out << "\n";
}

auto WriteTrend(const Trend& trend, const char* unit, std::ostream& out) -> bool
{
    out << Format("  %-28s %8.0f%s -> %8.0f%s  %+.0f%s", trend.name.c_str(), trend.first, unit,
                  trend.last, unit, trend.last - trend.first, unit);
    out << (trend.growing ? "  GROWING\n" : "\n");
    return trend.growing;
}

/// The samples trends compare: all but the startup seconds, when the run is long enough.
auto AfterStartup(const std::vector<Sample>& samples) -> std::vector<Sample>
{
    if (samples.size() < kLongEnoughToSkipStartup)
        return samples;

    return {samples.begin() + static_cast<long>(kStartupSeconds), samples.end()};
}

/// Memory, every GL object type and every cache that held anything. Returns what grew.
auto WriteTrends(const std::vector<Sample>& allSamples, std::ostream& out)
    -> std::vector<std::string>
{
    const auto samples = AfterStartup(allSamples);
    const bool skippedStartup = samples.size() < allSamples.size();
    std::vector<std::string> grew;
    const auto note = [&](const Trend& trend, const char* unit) {
        if (WriteTrend(trend, unit, out))
            grew.push_back(trend.name);
    };

    out << "trends (first minute -> last minute";
    out << (skippedStartup ? ", after the first 20 s):\n" : ", startup included):\n");
    const auto memory = SeriesOf(samples, "mem_mb");
    note(MeasureTrend("memory", memory, kMemoryRule), " MB");
    out << Format("  %-28s %+.1f MB a minute\n", "memory slope", RisePerMinute(memory));

    for (const auto& kind : KeysOf(samples, "gl"))
        note(MeasureTrend("gl " + kind, SeriesOf(samples, "gl", kind), kCountRule), "");

    for (const auto& cache : KeysOf(samples, "caches"))
    {
        const auto series = SeriesOf(samples, "caches", cache);

        if (Largest(series) > 0.0)
            note(MeasureTrend("cache " + cache, series, kCountRule), "");
    }

    return grew;
}

void WriteSyncs(const std::vector<Sample>& samples, std::ostream& out)
{
    const auto syncs = SeriesOf(samples, "syncs_per_s");
    const double average = Average(syncs);

    out << Format("engine syncs: %.1f/s average, %.0f/s at most", average, Largest(syncs));

    if (average > kSyncsWorthFlagging)
        out << "  FLAGGED: the show is re-synced to the engine every few frames";

    out << "\n";
}

/// `field` of latency `name` from each second that measured it.
auto LatencySeries(const std::vector<Sample>& samples, const std::string& name, const char* field)
    -> std::vector<double>
{
    std::vector<double> series;

    for (const auto& sample : samples)
    {
        const bool measured = sample.contains("latency") && sample["latency"].contains(name);

        if (measured)
            series.push_back(sample["latency"][name].value(field, 0.0));
    }

    return series;
}

auto Total(const std::vector<double>& values) -> double
{
    return std::accumulate(values.begin(), values.end(), 0.0);
}

void WriteLatencies(const std::vector<Sample>& samples, std::ostream& out)
{
    const auto names = KeysOf(samples, "latency");

    if (names.empty())
        return;

    out << "latency to the screen      p50    p95  worst ms  measured\n";

    for (const auto& name : names)
    {
        const double p50 = Median(LatencySeries(samples, name, "p50_ms"));
        const double p95 = Median(LatencySeries(samples, name, "p95_ms"));
        const double worst = Largest(LatencySeries(samples, name, "worst_ms"));
        const double count = Total(LatencySeries(samples, name, "count"));

        out << Format("  %-20s %7.1f %6.1f %9.1f %9.0f\n", name.c_str(), p50, p95, worst, count);
    }
}

/// Why the window missed display refreshes, and how the lanes' frames were shown.
void WritePacing(const std::vector<Sample>& samples, std::ostream& out)
{
    const auto count = [&](const char* event) { return Total(SeriesOf(samples, "events", event)); };

    out << Format("missed refreshes: busy %.0f, swap %.0f, wake %.0f; "
                  "lane frames shown again %.0f, never shown %.0f\n",
                  count("refresh_missed_busy"), count("refresh_missed_swap"),
                  count("refresh_missed_wake"), count("output_frame_repeated"),
                  count("output_frame_skipped"));
}

void WriteVerdict(const std::vector<std::string>& grew, std::ostream& out)
{
    if (grew.empty())
    {
        out << "growth: none flagged\n";
        return;
    }

    out << "growth flagged:";

    for (const auto& name : grew)
        out << " " << name << ";";

    out << "\n";
}

} // namespace

auto MeasureTrend(std::string name, const std::vector<double>& series, GrowthRule rule) -> Trend
{
    Trend trend;
    trend.name = std::move(name);

    if (series.empty())
        return trend;

    const size_t window = std::clamp<size_t>(series.size() / 3, 1, kTrendWindow);
    const std::vector<double> head(series.begin(), series.begin() + static_cast<long>(window));
    const std::vector<double> tail(series.end() - static_cast<long>(window), series.end());

    trend.first = Average(head);
    trend.last = Average(tail);

    const double rise = trend.last - trend.first;
    trend.growing = rise >= rule.minRise && rise >= rule.minFraction * trend.first;
    return trend;
}

auto RisePerMinute(const std::vector<double>& series) -> double
{
    if (series.size() < 2)
        return 0.0;

    const double count = static_cast<double>(series.size());
    const double meanTime = (count - 1.0) / 2.0;
    const double meanValue = Average(series);
    double covariance = 0.0;
    double variance = 0.0;

    for (size_t i = 0; i < series.size(); ++i)
    {
        const double fromMeanTime = static_cast<double>(i) - meanTime;
        covariance += fromMeanTime * (series[i] - meanValue);
        variance += fromMeanTime * fromMeanTime;
    }

    const double perSecond = covariance / variance;
    return perSecond * 60.0;
}

auto ReadSamples(std::istream& in) -> std::vector<Sample>
{
    std::vector<Sample> samples;
    std::string line;

    while (std::getline(in, line))
    {
        Sample sample = Sample::parse(line, nullptr, false);

        if (sample.is_object())
            samples.push_back(std::move(sample));
    }

    return samples;
}

void WriteReport(const std::vector<Sample>& samples, std::ostream& out)
{
    const double seconds = samples.empty() ? 0.0 : samples.back().value("t", 0.0);

    out << Format("perf_report: %zu samples over %d:%02d\n", samples.size(),
                  static_cast<int>(seconds) / 60, static_cast<int>(seconds) % 60);
    WriteFrames(samples, out);
    WriteLatencies(samples, out);
    WritePacing(samples, out);
    WriteGpu(samples, out);
    WriteCpu(samples, out);
    WriteNodes(samples, out);
    const auto grew = WriteTrends(samples, out);
    WriteSyncs(samples, out);
    WriteVerdict(grew, out);
}

void WriteTopStages(const nlohmann::json& trace, std::ostream& out)
{
    struct Stage {
        double totalMs{0.0};
        int count{0};
    };
    std::map<std::string, Stage> stages;

    for (const auto& event : trace.value("traceEvents", nlohmann::json::array()))
    {
        if (event.value("ph", "") != "X")
            continue;

        auto& stage = stages[event.value("name", "?")];
        stage.totalMs += event.value("dur", 0.0) / 1000.0;
        stage.count++;
    }

    std::vector<std::pair<double, std::string>> byTime;
    for (const auto& [name, stage] : stages)
        byTime.emplace_back(stage.totalMs, name);

    std::sort(byTime.rbegin(), byTime.rend());
    byTime.resize(std::min(byTime.size(), kTopStages));
    out << "top stages in the trace (total ms, times, average ms):\n";

    for (const auto& [totalMs, name] : byTime)
    {
        const Stage& stage = stages[name];
        out << Format("  %-52s %9.1f %7d %8.2f\n", name.c_str(), totalMs, stage.count,
                      totalMs / stage.count);
    }
}

} // namespace gv::perf

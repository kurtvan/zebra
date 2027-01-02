// The metrics (src/common/metrics/): percentiles, frame and latency summaries, CPU by thread
// name, the counters' balance and draining, and the perf line and JSON line of a sample.

#include "common/metrics/FrameClock.hpp"
#include "common/metrics/FrameStats.hpp"
#include "common/metrics/Metrics.hpp"
#include "common/metrics/MetricsSample.hpp"
#include "common/metrics/SystemStats.hpp"
#include "common/memory.hpp"
#include "common/ProfilerSystem.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <algorithm>
#include <atomic>
#include <chrono>
#include <thread>

using namespace gv::metrics;
using Catch::Approx;

namespace {

auto TextureCount(const Readings& readings) -> long long
{
    return readings.liveGlObjects[static_cast<size_t>(GlObject::Texture)];
}

auto FindStream(const Readings& readings, const std::string& name) -> const FrameSamples*
{
    const auto found = std::find_if(readings.frames.begin(), readings.frames.end(),
                                    [&](const FrameSamples& s) { return s.name == name; });

    return found == readings.frames.end() ? nullptr : &*found;
}

auto ExampleSample() -> MetricsSample
{
    Readings readings;
    readings.frames.push_back({"editor", {16.f, 17.f, 50.f}, {8.f, 8.f, 40.f}});
    readings.gauges.push_back({"lane 0", GaugeKind::GpuMs, 4.25});
    readings.gauges.push_back({"lane 0 \"isf\" programs", GaugeKind::CacheSize, 3});
    readings.liveGlObjects[static_cast<size_t>(GlObject::Program)] = 41;
    readings.events[static_cast<size_t>(Event::EngineSync)] = 10;

    SystemReading system{55.0, {{"editor", 62.0}, {"lane 0", 30.0}}, 812.0};
    return BuildSample(readings, system, 12.0, 5.0);
}

} // namespace

TEST_CASE("Percentile takes the nearest rank")
{
    CHECK(Percentile({}, 0.95) == 0.0);
    CHECK(Percentile({5.f}, 0.95) == 5.0);
    CHECK(Percentile({4.f, 1.f, 3.f, 2.f}, 0.5) == 2.0);

    std::vector<float> hundred;
    for (int i = 1; i <= 100; ++i)
        hundred.push_back(static_cast<float>(i));

    CHECK(Percentile(hundred, 0.95) == 95.0);
    CHECK(Percentile(hundred, 1.0) == 100.0);
}

TEST_CASE("the physical memory footprint is above 1 MB on every system")
{
    CHECK(gv::PhysicalFootprintBytes() > 1024 * 1024);
}

TEST_CASE("SummariseFrames gives fps, percentiles, slow frames and the busy share")
{
    const FrameSamples samples{"editor",
                               {16.f, 17.f, 16.f, 20.f, 40.f},
                               {8.f, 8.f, 8.f, 10.f, 30.f}};
    const FrameSummary summary = SummariseFrames(samples, 0.5);

    CHECK(summary.name == "editor");
    CHECK(summary.frames == 5);
    CHECK(summary.fps == Approx(10.0));
    CHECK(summary.averageMs == Approx(21.8));
    CHECK(summary.p50Ms == Approx(17.0));
    CHECK(summary.worstMs == Approx(40.0));
    CHECK(summary.over16Ms == 2); // 17 ms is display jitter, not a missed refresh
    CHECK(summary.over33Ms == 1);
    CHECK(summary.busyPercent == Approx(100.0 * 64.0 / 109.0));
}

TEST_CASE("SummariseFrames of a window with no frames is all zeros")
{
    const FrameSummary summary = SummariseFrames({"lane 2", {}, {}}, 1.0);

    CHECK(summary.frames == 0);
    CHECK(summary.fps == 0.0);
    CHECK(summary.worstMs == 0.0);
}

TEST_CASE("CpuByThreadName adds up threads by name, busiest first")
{
    const std::vector<ThreadTime> before = {{1, "editor", 10.0}, {2, "lane 0", 5.0}, {3, "", 1.0}};
    const std::vector<ThreadTime> after = {{1, "editor", 10.6},
                                           {2, "lane 0", 5.2},
                                           {3, "", 1.1},
                                           {4, "", 0.1},
                                           {5, "lane 0", 0.1}};

    const auto cpu = CpuByThreadName(before, after, 1.0);

    REQUIRE(cpu.size() == 3);
    CHECK(cpu[0].name == "editor");
    CHECK(cpu[0].percent == Approx(60.0));
    CHECK(cpu[1].name == "lane 0");
    CHECK(cpu[1].percent == Approx(30.0)); // a new thread counts all its time
    CHECK(cpu[2].name == "unnamed");
    CHECK(cpu[2].percent == Approx(20.0));
}

TEST_CASE("GL object counts balance as objects are made and deleted")
{
    const long long before = TextureCount(TakeReadings());

    CountGlCreated(GlObject::Texture, 3);
    CHECK(TextureCount(TakeReadings()) == before + 3);

    CountGlDeleted(GlObject::Texture, 2);
    CHECK(TextureCount(TakeReadings()) == before + 1);

    CountGlDeleted(GlObject::Texture, 1);
    CHECK(TextureCount(TakeReadings()) == before);
}

TEST_CASE("readings drain frames and events, and gauges report while they live")
{
    TakeReadings();

    {
        FrameClock clock("test stream");
        Gauge cache("test cache", GaugeKind::CacheSize);
        Gauge gpu("test gpu", GaugeKind::GpuMs);

        clock.EndFrame(1.0); // the first frame only starts the clock
        clock.EndFrame(1.0);
        clock.EndFrame(1.0);
        cache.Set(5);
        cache.Set(7);
        gpu.Set(2.0);
        gpu.Set(4.0);
        CountEvent(Event::EngineSync);

        const Readings readings = TakeReadings();
        const FrameSamples* stream = FindStream(readings, "test stream");
        REQUIRE(stream != nullptr);
        CHECK(stream->intervalsMs.size() == 2);
        CHECK(readings.events[static_cast<size_t>(Event::EngineSync)] == 1);

        for (const auto& gauge : readings.gauges)
        {
            if (gauge.name == "test cache")
                CHECK(gauge.value == 7.0); // the newest size
            if (gauge.name == "test gpu")
                CHECK(gauge.value == 3.0); // the average
        }

        const Readings again = TakeReadings();
        CHECK(FindStream(again, "test stream")->intervalsMs.empty());
        CHECK(again.events[static_cast<size_t>(Event::EngineSync)] == 0);
    }

    CHECK(FindStream(TakeReadings(), "test stream") == nullptr);
}

TEST_CASE("MergeReadings appends frames by stream and adds events")
{
    Readings total;
    total.frames.push_back({"editor", {16.f}, {4.f}});
    total.events[0] = 2;

    Readings later;
    later.frames.push_back({"editor", {17.f}, {5.f}});
    later.frames.push_back({"lane 0", {16.f}, {2.f}});
    later.events[0] = 3;
    MergeReadings(total, later);

    REQUIRE(total.frames.size() == 2);
    CHECK(total.frames[0].intervalsMs.size() == 2);
    CHECK(total.events[0] == 5);
}

TEST_CASE("the perf line says fps, GPU, CPU, memory, GL objects, caches and syncs")
{
    const std::string line = FormatPerfLine(ExampleSample());

    CHECK(line.starts_with("perf: editor 1 fps p95 50 ms worst 50 ms (1 over 33)"));
    CHECK(line.find("gpu 55% lane 0 4.2 ms") != std::string::npos);
    CHECK(line.find("cpu editor 62% lane 0 30%") != std::string::npos);
    CHECK(line.find("mem 812 MB") != std::string::npos);
    CHECK(line.find("gl programs 41") != std::string::npos);
    CHECK(line.find("caches lane 0 \"isf\" programs 3") != std::string::npos);
    CHECK(line.ends_with("syncs 2.0/s"));
}

TEST_CASE("the JSON line holds every metric and parses")
{
    const auto json = nlohmann::json::parse(FormatJsonLine(ExampleSample()));

    CHECK(json["t"] == 12.0);
    CHECK(json["mem_mb"] == 812.0);
    CHECK(json["gpu_pct"] == 55.0);
    CHECK(json["syncs_per_s"] == 2.0);
    CHECK(json["frames"]["editor"]["frames"] == 3);
    CHECK(json["frames"]["editor"]["worst_ms"] == 50.0);
    CHECK(json["frames"]["editor"]["over_33ms"] == 1);
    CHECK(json["gpu_ms"]["lane 0"] == 4.25);
    CHECK(json["caches"]["lane 0 \"isf\" programs"] == 3.0);
    CHECK(json["cpu_pct"]["lane 0"] == 30.0);
    CHECK(json["gl"]["programs"] == 41);
    CHECK(json["gl"].size() == kGlObjectKinds);
}

TEST_CASE("the perf line and JSON line name the live scene's five costliest nodes")
{
    Readings readings;
    readings.costliestNodes = {{"Scene 1: Raymarch", 6.25},
                               {"Scene 1: Contrast", 0.5},
                               {"c", 0.4},
                               {"d", 0.3},
                               {"e", 0.2},
                               {"f", 0.1}};
    const MetricsSample sample = BuildSample(readings, {}, 1.0, 1.0);

    const std::string line = FormatPerfLine(sample);
    CHECK(line.ends_with("nodes Scene 1: Raymarch 6.2 ms, Scene 1: Contrast 0.5 ms, c 0.4 ms, "
                         "d 0.3 ms, e 0.2 ms"));

    const auto json = nlohmann::json::parse(FormatJsonLine(sample));
    CHECK(json["nodes_ms"]["Scene 1: Raymarch"] == 6.25);
    CHECK(json["nodes_ms"].size() == 5);
}

TEST_CASE("the newest report of costliest nodes is what the readings hold")
{
    ReportCostliestNodes({{"old", 1.0}});
    ReportCostliestNodes({{"new", 2.0}});

    Readings total = TakeReadings();
    REQUIRE(total.costliestNodes.size() == 1);
    CHECK(total.costliestNodes[0].name == "new");

    ReportCostliestNodes({});
    MergeReadings(total, TakeReadings());
    CHECK(total.costliestNodes.empty());
}

TEST_CASE("the perf line and the JSON row show the same GPU percent from one set of readings")
{
    GpuAverage window;
    window.Add(70.0);
    window.Add(std::nullopt);
    window.Add(74.0);

    SystemReading system{window.Mean(), {}, 0.0};
    const MetricsSample sample = BuildSample({}, system, 5.0, 5.0);
    const auto json = nlohmann::json::parse(FormatJsonLine(sample));

    CHECK(json["gpu_pct"] == Approx(72.0).margin(0.05));
    CHECK(FormatPerfLine(sample).find("gpu 72%") != std::string::npos);
    CHECK(!GpuAverage{}.Mean().has_value());
}

TEST_CASE("the perf line says output off when the output window drew nothing")
{
    Readings readings;
    readings.frames.push_back({"output", {}, {}});
    readings.frames.push_back({"editor", {}, {}});
    const std::string line = FormatPerfLine(BuildSample(readings, {}, 5.0, 5.0));

    CHECK(line.find("output off") != std::string::npos);
    CHECK(line.find("editor 0 fps") != std::string::npos);
}

TEST_CASE("latencies drain by name and are summarised as p50, p95 and worst")
{
    TakeReadings();

    {
        Latency input("test input");
        input.Add(30.0);
        input.Add(10.0);
        input.Add(20.0);

        const Readings readings = TakeReadings();
        const auto found =
            std::find_if(readings.latencies.begin(), readings.latencies.end(),
                         [](const LatencySamples& s) { return s.name == "test input"; });
        REQUIRE(found != readings.latencies.end());

        const LatencySummary summary = SummariseLatency(*found);
        CHECK(summary.count == 3);
        CHECK(summary.p50Ms == 20.0);
        CHECK(summary.p95Ms == 30.0);
        CHECK(summary.worstMs == 30.0);
    }
}

TEST_CASE("a latency's recent median survives the sampler's draining and follows the newest")
{
    Latency audio("test audio");
    CHECK_FALSE(audio.RecentMedianMs().has_value());

    audio.Add(50.0);
    audio.Add(10.0);
    audio.Add(30.0);
    TakeReadings();
    CHECK(audio.RecentMedianMs() == 30.0);

    // Only the last kRecentLatencies count.
    for (size_t i = 0; i < kRecentLatencies; ++i)
        audio.Add(70.0);
    CHECK(audio.RecentMedianMs() == 70.0);
}

TEST_CASE("the perf line and JSON line show latencies, missed refreshes and lane frames")
{
    Readings readings;
    readings.latencies.push_back({"input", {30.f, 45.f}});
    readings.latencies.push_back({"audio", {}}); // nothing measured: left out
    readings.events[static_cast<size_t>(Event::RefreshMissedSwap)] = 3;
    readings.events[static_cast<size_t>(Event::OutputFrameRepeated)] = 2;
    const MetricsSample sample = BuildSample(readings, {}, 5.0, 5.0);

    const std::string line = FormatPerfLine(sample);
    CHECK(line.find("latency input 30/45 ms ·") != std::string::npos);
    CHECK(line.find("audio") == std::string::npos);
    CHECK(line.find("missed refreshes busy 0 swap 3 wake 0") != std::string::npos);
    CHECK(line.find("output frames repeated 2 skipped 0") != std::string::npos);

    const auto json = nlohmann::json::parse(FormatJsonLine(sample));
    CHECK(json["latency"]["input"]["p95_ms"] == 45.0);
    CHECK(json["latency"]["input"]["count"] == 2);
    CHECK(json["events"]["refresh_missed_swap"] == 3);
    CHECK(json["events"]["output_frame_repeated"] == 2);
}

TEST_CASE("a frame clock paced on the display times frames by when they reach the screen")
{
    TakeReadings();
    FrameClock clock("test shown");
    const auto start = std::chrono::steady_clock::time_point(std::chrono::seconds(100));
    const auto refresh = std::chrono::microseconds(16'667);

    clock.EndFrameShownAt(2.0, start);
    clock.EndFrameShownAt(2.0, start + refresh);
    clock.EndFrameShownAt(2.0, start + 3 * refresh); // missed two refreshes

    const Readings readings = TakeReadings();
    const FrameSamples* stream = FindStream(readings, "test shown");
    REQUIRE(stream != nullptr);
    REQUIRE(stream->intervalsMs.size() == 2);
    CHECK(stream->intervalsMs[0] == Approx(16.667));
    CHECK(stream->intervalsMs[1] == Approx(33.334));
}

TEST_CASE("ReadThreadTimes reports a busy thread of this process by name")
{
#if !defined(__linux__)
    std::atomic<bool> stop{false};
    std::thread worker([&stop] {
        gv::profiler::NameThreadForSystem("Busy test thread");
        volatile double sum = 0.0;
        while (!stop.load())
            sum += 1.0; // burn CPU so the thread accrues time
    });

    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // let it accrue some CPU time
    const auto times = ReadThreadTimes(); // read while the worker is still running
    const auto found = std::find_if(times.begin(), times.end(),
                                    [](const ThreadTime& t) { return t.name == "Busy test thread"; });

    stop = true;
    worker.join();

    REQUIRE(found != times.end());
    CHECK(found->cpuSeconds > 0.0);
#else
    CHECK(ReadThreadTimes().empty()); // Linux reports no threads for now
#endif
}

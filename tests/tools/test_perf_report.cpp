// perf_report (tools/perf_report/PerfReport.hpp): trends and growth on made-up series, reading a
// metrics file, the summary flagging a leak, constant re-syncs and a slow editor, and latencies.

#include "PerfReport.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <sstream>

using namespace gv::perf;

namespace {

/// A metrics file of `seconds` lines: memory climbing by `mbPerSecond`, textures leaking one a
/// second if `leak`, the engine re-synced `syncsPerSecond`.
auto MetricsFile(int seconds, double mbPerSecond, bool leak, double syncsPerSecond) -> std::string
{
    std::string file;

    for (int t = 1; t <= seconds; ++t)
    {
        Sample sample;
        sample["t"] = t;
        sample["window_s"] = 1.0;
        sample["mem_mb"] = 400.0 + mbPerSecond * t;
        sample["gpu_pct"] = 40.0;
        sample["syncs_per_s"] = syncsPerSecond;
        sample["frames"]["editor"] = {{"frames", 40},     {"fps", 40.0},     {"p95_ms", 30.0},
                                      {"worst_ms", 45.0}, {"over_16ms", 20}, {"over_33ms", 3},
                                      {"busy_pct", 90.0}};
        sample["frames"]["lane 0"] = {{"frames", 60},     {"fps", 60.0},    {"p95_ms", 17.0},
                                      {"worst_ms", 18.0}, {"over_16ms", 0}, {"over_33ms", 0},
                                      {"busy_pct", 15.0}};
        sample["gl"]["textures"] = leak ? 100 + t : 100;
        sample["gl"]["programs"] = 40;
        sample["cpu_pct"]["editor"] = 70.0;
        file += sample.dump() + "\n";
    }

    return file;
}

auto Report(const std::string& file) -> std::string
{
    std::istringstream in(file);
    std::ostringstream out;
    WriteReport(ReadSamples(in), out);
    return out.str();
}

auto Has(const std::string& text, const std::string& part) -> bool
{
    return text.find(part) != std::string::npos;
}

} // namespace

TEST_CASE("MeasureTrend compares the first minute with the last")
{
    std::vector<double> rising;
    for (int t = 0; t < 180; ++t)
        rising.push_back(400.0 + t * 0.2);

    const Trend trend = MeasureTrend("memory", rising, {10.0, 0.03});
    CHECK(trend.first == 400.0 + 0.2 * 29.5);
    CHECK(trend.last == 400.0 + 0.2 * 149.5);
    CHECK(trend.growing);
}

TEST_CASE("MeasureTrend doesn't flag a flat or noisy series")
{
    const std::vector<double> flat(180, 120.0);
    CHECK_FALSE(MeasureTrend("textures", flat, {2.0, 0.05}).growing);

    std::vector<double> noisy;
    for (int t = 0; t < 180; ++t)
        noisy.push_back(t % 2 == 0 ? 118.0 : 122.0);

    CHECK_FALSE(MeasureTrend("textures", noisy, {2.0, 0.05}).growing);
}

TEST_CASE("MeasureTrend needs both the absolute and the relative rise")
{
    std::vector<double> small;
    for (int t = 0; t < 180; ++t)
        small.push_back(t < 90 ? 1000.0 : 1012.0); // +12 MB, but only 1.2 %

    CHECK_FALSE(MeasureTrend("memory", small, {10.0, 0.03}).growing);
    CHECK(MeasureTrend("memory", small, {10.0, 0.01}).growing);
}

TEST_CASE("MeasureTrend of a short run compares its thirds")
{
    const Trend trend = MeasureTrend("textures", {1, 1, 1, 5, 5, 5, 9, 9, 9}, {2.0, 0.05});

    CHECK(trend.first == 1.0);
    CHECK(trend.last == 9.0);
    CHECK(trend.growing);
}

TEST_CASE("RisePerMinute is the slope of the closest straight line")
{
    CHECK(RisePerMinute({}) == 0.0);
    CHECK(RisePerMinute({5.0}) == 0.0);
    CHECK(RisePerMinute({1.0, 2.0, 3.0, 4.0}) == Catch::Approx(60.0));
    CHECK(RisePerMinute({10.0, 12.0, 10.0, 12.0, 10.0, 12.0}) == Catch::Approx(0.0).margin(25.0));
    CHECK(RisePerMinute({9.0, 8.0, 7.0}) == Catch::Approx(-60.0));
}

TEST_CASE("the report gives memory's slope after startup")
{
    const std::string report = Report(MetricsFile(180, 0.5, false, 0.0));

    CHECK(Has(report, "memory slope                 +30.0 MB a minute"));
}

TEST_CASE("ReadSamples skips lines that aren't JSON objects")
{
    std::istringstream in("{\"t\":1}\nnot json\n[1,2]\n\n{\"t\":2}\n");

    CHECK(ReadSamples(in).size() == 2);
}

TEST_CASE("the report names a growing leak and nothing else")
{
    const std::string report = Report(MetricsFile(180, 0.2, true, 0.0));

    CHECK(Has(report, "perf_report: 180 samples over 3:00"));
    CHECK(Has(report, "growth flagged: memory; gl textures;"));
    CHECK_FALSE(Has(report, "gl programs; "));
}

TEST_CASE("the report of a steady run flags no growth")
{
    const std::string report = Report(MetricsFile(180, 0.0, false, 0.0));

    CHECK(Has(report, "growth: none flagged"));
    CHECK(Has(report, "engine syncs: 0.0/s average"));
    CHECK_FALSE(Has(report, "FLAGGED: the show is re-synced"));
}

TEST_CASE("the report flags constant engine syncs and an editor slower than the lanes")
{
    const std::string report = Report(MetricsFile(60, 0.0, false, 55.0));

    CHECK(Has(report, "engine syncs: 55.0/s average"));
    CHECK(Has(report, "FLAGGED: the show is re-synced"));
    CHECK(Has(report, "FLAGGED: the editor shows 40 fps while the lanes draw 60"));
    CHECK(Has(report, "cpu (average of one core): editor 70%"));
}

TEST_CASE("the top stages of a trace add up each zone's time, longest first")
{
    const auto trace = nlohmann::json::parse(R"({"traceEvents":[
        {"ph":"M","name":"thread_name","args":{"name":"Lane 0"}},
        {"ph":"X","name":"Lane: live frame","ts":0,"dur":4000},
        {"ph":"X","name":"Editor: Shell","ts":0,"dur":9000},
        {"ph":"X","name":"Lane: live frame","ts":16000,"dur":6000}]})");
    std::ostringstream out;

    WriteTopStages(trace, out);
    const std::string report = out.str();

    const auto shell = report.find("Editor: Shell");
    const auto lane = report.find("Lane: live frame");
    REQUIRE(shell != std::string::npos);
    REQUIRE(lane != std::string::npos);
    CHECK(lane < shell); // 10 ms in all beats 9 ms
    CHECK(Has(report, "10.0       2     5.00"));
    CHECK_FALSE(Has(report, "thread_name"));
}

TEST_CASE("the report gives latencies, missed refreshes by cause and the costliest nodes")
{
    std::string file;

    for (int t = 1; t <= 10; ++t)
    {
        Sample sample;
        sample["t"] = t;
        sample["nodes_ms"]["Scene 1: Contrast"] = 0.5;

        if (t > 5) // live for the second half only
            sample["nodes_ms"]["Scene 2: Raymarch"] = 8.0;

        sample["latency"]["input"] = {{"count", 3},
                                      {"p50_ms", 30.0},
                                      {"p95_ms", 45.0},
                                      {"worst_ms", 40.0 + t}};
        sample["events"] = {{"refresh_missed_busy", 1},
                            {"refresh_missed_swap", 2},
                            {"refresh_missed_wake", 0},
                            {"output_frame_repeated", 0},
                            {"output_frame_skipped", 1}};
        file += sample.dump() + "\n";
    }

    const std::string report = Report(file);
    CHECK(Has(report, "costliest nodes (ms a frame while live): Scene 2: Raymarch 8.0, "
                      "Scene 1: Contrast 0.5\n"));

    CHECK(Has(report, "  input                   30.0   45.0      50.0        30"));
    CHECK(Has(report, "missed refreshes: busy 10, swap 20, wake 0;"));
    CHECK(Has(report, "never shown 10"));
}

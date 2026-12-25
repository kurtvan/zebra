// The command line (app/AppOptions.hpp): flags that stand alone, flags with a value, a bare show
// path, and what's ignored.

#include "app/AppOptions.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>
#include <vector>

using namespace gv;

namespace {

auto Parse(std::vector<std::string> args) -> app::AppOptions
{
    args.insert(args.begin(), "zebra");
    std::vector<char*> argv;
    for (auto& arg : args)
        argv.push_back(arg.data());

    return app::ParseOptions(static_cast<int>(argv.size()), argv.data());
}

} // namespace

TEST_CASE("no flags start the app normally on a blank show")
{
    const auto options = Parse({});

    CHECK_FALSE(options.smoke);
    CHECK_FALSE(options.performance);
    CHECK(options.smokeSeconds == 20.0);
    CHECK(options.smokeCutSeconds == 2.0);
    CHECK(options.smokeRenderFps == app::kRenderFps);
}

TEST_CASE("flags that stand alone switch their option on")
{
    const auto options =
        Parse({"--smoke", "--smoke-edits", "--smoke-random", "--smoke-crash", "--smoke-recover",
               "--smoke-focus", "--smoke-no-editor", "--smoke-vsync", "--smoke-live-preview",
               "--smoke-output", "--smoke-output-unplug"});

    CHECK(options.smoke);
    CHECK(options.smokeEdits);
    CHECK(options.smokeRandom);
    CHECK(options.smokeCrash);
    CHECK(options.smokeRecover);
    CHECK(options.smokeFocus);
    CHECK(options.smokeNoEditor);
    CHECK(options.smokeLivePreview);
    CHECK(options.smokeVsync);
    CHECK(options.smokeOutput);
    CHECK(options.smokeOutputUnplug);
}

TEST_CASE("flags with a value take the next argument")
{
    const auto options =
        Parse({"--smoke-seconds", "12.5", "--smoke-cut-every", "0", "--smoke-layer",
               "texture:noise", "--smoke-render", "out.mp4", "--smoke-render-fps", "60",
               "--smoke-editor-busy", "20", "--smoke-menu-open", "2", "--performance", "show.txt"});

    CHECK(options.smokeSeconds == 12.5);
    CHECK(options.smokeCutSeconds == 0.0);
    CHECK(options.smokeLayer == "texture:noise");
    CHECK(options.smokeRender == "out.mp4");
    CHECK(options.smokeRenderFps == 60);
    CHECK(options.smokeEditorBusyMs == 20.0);
    CHECK(options.smokeMenuSeconds == 2.0);
    REQUIRE(options.performance);
    CHECK(*options.performance == "show.txt");
}

TEST_CASE("a bare path ending in .json is the show to open")
{
    const auto options = Parse({"--smoke", "/tmp/show.json"});

    REQUIRE(options.performance);
    CHECK(*options.performance == "/tmp/show.json");
}

TEST_CASE("unknown flags and a value flag at the end are ignored")
{
    const auto options = Parse({"--help", "--smoke-seconds"});

    CHECK_FALSE(options.smoke);
    CHECK(options.smokeSeconds == 20.0);
    CHECK_FALSE(options.performance);
}

TEST_CASE("the perf trace flags take the trace's file, not the show's, and how long to record")
{
    const auto options =
        Parse({"--perf-trace", "/tmp/trace.json", "--perf-trace-seconds", "10", "show.json"});

    CHECK(options.perfTrace == "/tmp/trace.json");
    CHECK(options.perfTraceSeconds == 10.0);
    REQUIRE(options.performance);
    CHECK(*options.performance == "show.json");
}

TEST_CASE("the metrics flags name the metrics file and the perf line's period")
{
    const auto defaults = Parse({});
    CHECK(defaults.perfMetrics.empty());
    CHECK(defaults.perfLogSeconds == 5.0);

    const auto options = Parse({"--perf-metrics", "run.jsonl", "--perf-log-every", "2"});
    CHECK(options.perfMetrics == "run.jsonl");
    CHECK(options.perfLogSeconds == 2.0);
}

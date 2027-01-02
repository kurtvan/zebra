// The trace export: valid JSON in the Chrome trace format Perfetto opens, one named track per
// thread and GPU context, and every zone a complete event that nests inside its parent.

#include "common/TraceExport.hpp"

#include <catch2/catch_test_macros.hpp>
#include <nlohmann/json.hpp>

#include <filesystem>
#include <fstream>
#include <map>
#include <sstream>
#include <thread>

using namespace gv::profiler;

namespace {

auto ExampleTracks() -> std::vector<TrackSnapshot>
{
    TrackSnapshot editor{"Editor", TrackKind::Thread, 1, {}};
    editor.zones.push_back({"Editor: \"inner\"", nullptr, 2'000, 3'000});
    editor.zones.push_back({"Editor: frame", nullptr, 1'000, 9'000});

    TrackSnapshot lane{"Lane 1", TrackKind::Thread, 2, {}};
    lane.zones.push_back({"Lane: step", "Kaleidoscope", 1'500, 4'250});

    TrackSnapshot gpu{"GPU: Lane 1", TrackKind::Gpu, 3, {}};
    gpu.zones.push_back({"Lane: live frame", nullptr, 2'000, 6'000});
    return {editor, lane, gpu};
}

auto ExportAsJson(const std::vector<TrackSnapshot>& tracks) -> nlohmann::json
{
    std::ostringstream out;
    WriteChromeTrace(tracks, 1'000, out);
    return nlohmann::json::parse(out.str());
}

auto EventsWithPhase(const nlohmann::json& trace, const std::string& phase)
    -> std::vector<nlohmann::json>
{
    std::vector<nlohmann::json> events;
    for (const auto& event : trace["traceEvents"])
    {
        if (event["ph"] == phase)
            events.push_back(event);
    }
    return events;
}

} // namespace

TEST_CASE("the trace is valid JSON with one named track per thread and GPU context")
{
    const nlohmann::json trace = ExportAsJson(ExampleTracks());

    std::map<std::pair<int, int>, std::string> names;
    for (const auto& event : EventsWithPhase(trace, "M"))
    {
        if (event["name"] != "thread_name")
            continue;

        const auto key = std::pair{event["pid"].get<int>(), event["tid"].get<int>()};
        CHECK(names.count(key) == 0);
        names[key] = event["args"]["name"];
    }

    CHECK(names.size() == 3);
    CHECK(names[{1, 1}] == "Editor");
    CHECK(names[{1, 2}] == "Lane 1");
    CHECK(names[{2, 3}] == "GPU: Lane 1");
}

TEST_CASE("zones are complete events, parents first, in microseconds from the trace's start")
{
    const auto zones = EventsWithPhase(ExportAsJson(ExampleTracks()), "X");
    REQUIRE(zones.size() == 4);

    const auto& frame = zones[0];
    const auto& inner = zones[1];
    CHECK(frame["name"] == "Editor: frame");
    CHECK(frame["ts"].get<double>() == 0.0);
    CHECK(frame["dur"].get<double>() == 8.0);
    CHECK(inner["name"] == "Editor: \"inner\"");
    CHECK(inner["ts"].get<double>() >= frame["ts"].get<double>());

    const double innerEnd = inner["ts"].get<double>() + inner["dur"].get<double>();
    CHECK(innerEnd <= frame["ts"].get<double>() + frame["dur"].get<double>());

    CHECK(zones[2]["dur"].get<double>() == 2.75);
    CHECK(zones[2]["args"]["detail"] == "Kaleidoscope");
    CHECK(zones[3]["pid"] == 2);
}

TEST_CASE("a recorded trace saves to a file that parses")
{
    StartRecording();
    std::thread([] {
        NameThisThread("Save test");
        GV_ZONE("saved zone");
    }).join();
    StopRecording();

    const auto file = std::filesystem::temp_directory_path() / "gv-test-trace.json";
    REQUIRE(SaveTrace(file).empty());

    std::ifstream in(file);
    const nlohmann::json trace = nlohmann::json::parse(in);
    bool found = false;
    for (const auto& event : trace["traceEvents"])
        found = found || event["name"] == "saved zone";

    CHECK(found);
    in.close(); // Windows will not delete a file that is still open; POSIX would, but close anyway.
    std::filesystem::remove(file);
}

TEST_CASE("an arrow between two zones is a flow start and finish with one id")
{
    TrackSnapshot input{"Input", TrackKind::Thread, 1, {}};
    ZoneRecord event{"Input: event", nullptr, 2'000, 2'010};
    event.flowOut = 7;
    input.zones.push_back(event);

    TrackSnapshot editor{"Editor", TrackKind::Thread, 2, {}};
    ZoneRecord shown{"Input: shown", nullptr, 30'000, 30'010};
    shown.flowIn = 7;
    editor.zones.push_back(shown);

    const nlohmann::json trace = ExportAsJson({input, editor});
    const auto starts = EventsWithPhase(trace, "s");
    const auto finishes = EventsWithPhase(trace, "f");

    REQUIRE(starts.size() == 1);
    REQUIRE(finishes.size() == 1);
    CHECK(starts[0]["id"] == 7);
    CHECK(finishes[0]["id"] == 7);
    CHECK(starts[0]["tid"] == 1);
    CHECK(finishes[0]["tid"] == 2);
    CHECK(finishes[0]["bp"] == "e");
    CHECK(finishes[0]["ts"] == 29.0); // the finishing zone's start, from the trace's origin
}

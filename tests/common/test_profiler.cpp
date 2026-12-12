// The profiler's core: zones nest, the ring keeps the newest zones, each thread gets its own
// track, GPU zones are placed in order, and a zone costs next to nothing while tracing is off.

#include "common/Profiler.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <chrono>
#include <thread>

using namespace gv::profiler;

namespace {

auto FindTrack(const std::vector<TrackSnapshot>& tracks, const std::string& name)
    -> const TrackSnapshot*
{
    const auto found = std::find_if(tracks.begin(), tracks.end(),
                                    [&](const TrackSnapshot& track) { return track.name == name; });
    return found != tracks.end() ? &*found : nullptr;
}

auto FindZone(const TrackSnapshot& track, const std::string& name) -> const ZoneRecord*
{
    for (const ZoneRecord& zone : track.zones)
    {
        if (name == zone.name)
            return &zone;
    }
    return nullptr;
}

} // namespace

TEST_CASE("the zone ring keeps the newest zones, oldest first, across the wrap point")
{
    ZoneRing ring(4);

    for (std::uint64_t i = 0; i < 10; ++i)
        ring.Push({"zone", nullptr, i, i + 1});

    // The oldest slot is the one a writer would fill next, so a copy leaves it out.
    const auto zones = ring.Copy();
    REQUIRE(zones.size() == 3);
    CHECK(zones.front().startNs == 7);
    CHECK(zones.back().startNs == 9);
    CHECK(ring.Written() == 10);
}

TEST_CASE("a zone inside another lies within it, on the same thread's track")
{
    std::thread([] {
        NameThisThread("Nesting test");
        StartRecording();
        {
            GV_ZONE("outer");
            {
                GV_ZONE("inner");
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            }
        }
        StopRecording();
    }).join();

    const auto tracks = SnapshotTracks();
    const TrackSnapshot* track = FindTrack(tracks, "Nesting test");
    REQUIRE(track != nullptr);

    const ZoneRecord* outer = FindZone(*track, "outer");
    const ZoneRecord* inner = FindZone(*track, "inner");
    REQUIRE(outer != nullptr);
    REQUIRE(inner != nullptr);
    CHECK(outer->startNs <= inner->startNs);
    CHECK(inner->endNs <= outer->endNs);
    CHECK(inner->endNs - inner->startNs >= 1'000'000);
}

TEST_CASE("each thread records on a track of its own")
{
    StartRecording();
    auto recordOn = [](const char* thread) {
        NameThisThread(thread);
        GV_ZONE("work");
    };
    std::thread(recordOn, "Track test A").join();
    std::thread(recordOn, "Track test B").join();
    StopRecording();

    const auto tracks = SnapshotTracks();
    const TrackSnapshot* a = FindTrack(tracks, "Track test A");
    const TrackSnapshot* b = FindTrack(tracks, "Track test B");
    REQUIRE(a != nullptr);
    REQUIRE(b != nullptr);
    CHECK(a->id != b->id);
    CHECK(a->zones.size() == 1);
    CHECK(b->zones.size() == 1);
}

TEST_CASE("a zone's detail is kept with it")
{
    std::thread([] {
        NameThisThread("Detail test");
        StartRecording();
        {
            Zone zone("step");
            zone.Describe(std::string("Kaleidoscope"));
        }
        StopRecording();
    }).join();

    const auto tracks = SnapshotTracks();
    const TrackSnapshot* track = FindTrack(tracks, "Detail test");
    REQUIRE(track != nullptr);
    REQUIRE(track->zones.size() == 1);
    CHECK(std::string(track->zones.front().detail) == "Kaleidoscope");
}

TEST_CASE("GPU zones are placed in order, never before they were sent")
{
    StartRecording();
    GpuTrack gpu("GPU placement test");
    const std::uint64_t sent = NowNs();
    gpu.Record("first", sent, 5'000);
    gpu.Record("second", sent + 1'000, 2'000); // sent while the first still ran
    gpu.Record("third", sent + 50'000, 1'000); // sent after both finished
    StopRecording();

    const auto tracks = SnapshotTracks();
    const TrackSnapshot* track = FindTrack(tracks, "GPU placement test");
    REQUIRE(track != nullptr);
    REQUIRE(track->zones.size() == 3);
    CHECK(track->kind == TrackKind::Gpu);
    CHECK(track->zones[1].startNs == sent + 5'000);
    CHECK(track->zones[1].endNs == sent + 7'000);
    CHECK(track->zones[2].startNs == sent + 50'000);
}

TEST_CASE("while tracing is off a zone records nothing and costs only a check")
{
    StopRecording();
    if (ActiveOutputs() != 0)
        SKIP("Instruments is recording signposts");

    constexpr int kZones = 10'000'000;
    const std::uint64_t start = NowNs();
    std::thread([] {
        NameThisThread("Overhead test");
        for (int i = 0; i < kZones; ++i)
            GV_ZONE("off");
    }).join();
    const double nsPerZone = static_cast<double>(NowNs() - start) / kZones;

    CHECK(nsPerZone < 10.0); // a recorded zone reads the clock twice and writes a record
    CHECK(FindTrack(SnapshotTracks(), "Overhead test") == nullptr);
}

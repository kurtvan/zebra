// The latency bookkeeping (common/metrics/LatencyLedger.hpp), with made-up timestamps: inputs
// and MIDI cuts to the frame that showed them, and the age of each new lane frame shown.

#include "common/metrics/LatencyLedger.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv::metrics;

namespace {

constexpr std::uint64_t kMs = 1'000'000;

auto LaneFrame(long long tick, std::uint64_t scene, std::uint64_t atMs) -> LaneFrameTimes
{
    // Modulated at atMs, audio 5 ms before, finished drawing 4 ms after.
    return {tick, scene, atMs * kMs, (atMs - 5) * kMs, (atMs + 4) * kMs};
}

} // namespace

TEST_CASE("the oldest input since the last frame shown is measured once, with its arrow")
{
    LatencyLedger ledger;

    const std::uint64_t flow = ledger.NoteInput(100 * kMs);
    CHECK(flow != 0);
    CHECK(ledger.NoteInput(110 * kMs) == 0); // a newer input waits with the oldest

    const ShownLatencies shown = ledger.NoteFrameShown(140 * kMs, {});
    REQUIRE(shown.input);
    CHECK(*shown.input == 40.0);
    CHECK(shown.inputFlow == flow);

    const ShownLatencies next = ledger.NoteFrameShown(157 * kMs, {});
    CHECK_FALSE(next.input);
    CHECK(next.inputFlow == 0);
    CHECK(ledger.NoteInput(160 * kMs) != flow);
}

TEST_CASE("a new lane frame's modulation, audio and age are measured when it is first shown")
{
    LatencyLedger ledger;

    const ShownLatencies first = ledger.NoteFrameShown(130 * kMs, LaneFrame(1, 9, 100));
    REQUIRE(first.modulation);
    CHECK(*first.modulation == 30.0);
    CHECK(*first.audio == 35.0);
    CHECK(*first.laneFrameAge == 26.0);
    CHECK(first.laneFramesRepeated == 0);

    const ShownLatencies again = ledger.NoteFrameShown(147 * kMs, LaneFrame(1, 9, 100));
    CHECK_FALSE(again.modulation);
    CHECK(again.laneFramesRepeated == 1);

    const ShownLatencies jumped = ledger.NoteFrameShown(164 * kMs, LaneFrame(4, 9, 150));
    CHECK(jumped.laneFramesSkipped == 2); // ticks 2 and 3 were never shown
    CHECK(*jumped.modulation == 14.0);
}

TEST_CASE("a lane frame with no audio or no frame at all measures nothing for them")
{
    LatencyLedger ledger;

    LaneFrameTimes silent = LaneFrame(1, 9, 100);
    silent.audioNs = 0;
    const ShownLatencies shown = ledger.NoteFrameShown(120 * kMs, silent);
    CHECK(shown.modulation);
    CHECK_FALSE(shown.audio);

    const ShownLatencies none = ledger.NoteFrameShown(140 * kMs, {});
    CHECK_FALSE(none.modulation);
    CHECK(none.laneFramesRepeated == 0);
}

TEST_CASE("a MIDI cut is measured when the first frame of another scene is shown")
{
    LatencyLedger ledger;
    ledger.NoteFrameShown(100 * kMs, LaneFrame(1, 9, 90));

    ledger.NoteMidiCut(105 * kMs);
    CHECK_FALSE(ledger.NoteFrameShown(117 * kMs, LaneFrame(2, 9, 105)).midiCut);

    const ShownLatencies cut = ledger.NoteFrameShown(150 * kMs, LaneFrame(3, 12, 120));
    REQUIRE(cut.midiCut);
    CHECK(*cut.midiCut == 45.0);
    CHECK_FALSE(ledger.NoteFrameShown(167 * kMs, LaneFrame(4, 13, 140)).midiCut);
}

TEST_CASE("a MIDI cut that never changes the scene is given up after ten seconds")
{
    LatencyLedger ledger;
    ledger.NoteFrameShown(100 * kMs, LaneFrame(1, 9, 90));
    ledger.NoteMidiCut(105 * kMs);

    ledger.NoteFrameShown(11'000 * kMs, LaneFrame(2, 9, 10'990));

    CHECK_FALSE(ledger.NoteFrameShown(11'020 * kMs, LaneFrame(3, 12, 11'000)).midiCut);
}

TEST_CASE("a new lane frame's audio latency is split into stages that add up to it")
{
    LatencyLedger ledger;
    LaneFrameTimes lane = LaneFrame(1, 9, 100); // audio at 95, ticked at 100, published at 104
    lane.drawStartNs = 101 * kMs;
    lane.presentedNs = 110 * kMs;

    const ShownLatencies shown =
        ledger.NoteFrameShown(WindowFrameTimes{140 * kMs, 125 * kMs}, lane);
    const AudioStages& stages = shown.audioStages;
    REQUIRE(stages.audioToTick);
    CHECK(*stages.audioToTick == 5.0);
    CHECK(*stages.tickToLane == 1.0);
    CHECK(*stages.laneDraw == 3.0);
    CHECK(*stages.laneToOutput == 6.0);
    CHECK(*stages.outputToSwap == 15.0);
    CHECK(*stages.swapToScreen == 15.0);
    CHECK(*shown.audio == 45.0);
}

TEST_CASE("audio stages whose times aren't known are left out")
{
    LatencyLedger ledger;
    LaneFrameTimes lane = LaneFrame(1, 9, 100);
    lane.audioNs = 0;

    const AudioStages stages = ledger.NoteFrameShown(140 * kMs, lane).audioStages;
    CHECK_FALSE(stages.audioToTick);
    CHECK_FALSE(stages.tickToLane); // the lane's draw start wasn't stamped
    CHECK_FALSE(stages.swapToScreen);
}

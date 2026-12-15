// The Beat node's tracker (engine/BeatTracker.cpp) on synthetic click tracks and synthetic music:
// the tempo it finds, where its beats land, the lead, and what it does before and after it locks.

#include "engine/BeatTracker.hpp"
#include "engine/ClickTrack.hpp"
#include "engine/SyntheticMusic.hpp"

#include <catch2/catch_test_macros.hpp>
#include <catch2/generators/catch_generators.hpp>
#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <numbers>
#include <string>
#include <vector>

using namespace gv;
using Catch::Matchers::WithinAbs;
using test::ClickTrack;
using test::kRate;
using test::SteadyClicks;

namespace {

constexpr size_t kTickFrames = kRate / 60; //!< The engine feeds a 60th of a second at a time.

/// Clicks with no steady beat: gaps from 0.25 to 0.95 s, from a fixed seed.
auto IrregularClicks(double from, double to) -> std::vector<double>
{
    std::vector<double> clicks;
    std::uint32_t seed = 12345;

    for (double at = from; at < to;)
    {
        clicks.push_back(at);
        seed = seed * 1664525u + 1013904223u;
        at += 0.25 + 0.7 * static_cast<double>(seed >> 8) / static_cast<double>(1u << 24);
    }

    return clicks;
}

/// One beat as the pulse showed it: the tick it was first seen, and the moment it fell on.
struct SeenBeat {
    double seenAt{0.0};
    double fellAt{0.0};
    bool locked{false};
};

/// The distance from `at` to the nearest of `clicks`.
auto NearestClick(const std::vector<double>& clicks, double at) -> double
{
    double nearest = std::numeric_limits<double>::infinity();

    for (double click : clicks)
        nearest = std::min(nearest, std::abs(click - at));

    return nearest;
}

/// What the tracker did, tick by tick, over a piece of audio.
struct Following {
    std::vector<SeenBeat> beats; //!< Each new beat as StateAhead showed it.
    std::vector<double> locks;   //!< When it locked.
    std::vector<double> unlocks; //!< When it unlocked.
    double worstBpmError{0.0};   //!< Once locked, the furthest its tempo was from the music's.
};

/// Feeds `stereo` a tick at a time, noting each new beat as StateAhead(`lead`) shows it, when it
/// locks and unlocks, and how far its tempo strays from `bpm` (if given) once locked.
auto FollowMusic(engine::BeatTracker& tracker,
                 const std::vector<float>& stereo,
                 double lead = 0.0,
                 double bpm = 0.0) -> Following
{
    Following following;
    double lastSince = std::numeric_limits<double>::infinity();
    bool wasLocked = false;

    for (size_t at = 0; at < stereo.size(); at += kTickFrames * 2)
    {
        const size_t count = std::min(kTickFrames * 2, stereo.size() - at);
        tracker.Listen(std::span<const float>(stereo).subspan(at, count), kRate);

        const engine::BeatState state = tracker.StateAhead(lead);
        const double now = tracker.SecondsHeard();
        const bool newBeat = state.secondsSinceBeat < lastSince;
        const bool lockChanged = state.locked != wasLocked;
        lastSince = state.secondsSinceBeat;
        wasLocked = state.locked;

        if (newBeat && std::isfinite(state.secondsSinceBeat))
            following.beats.push_back({now, now - state.secondsSinceBeat, state.locked});

        if (lockChanged)
            (state.locked ? following.locks : following.unlocks).push_back(now);

        if (bpm > 0.0 && !following.locks.empty())
            following.worstBpmError = std::max(following.worstBpmError, std::abs(state.bpm - bpm));
    }

    return following;
}

/// Feeds `stereo` a tick at a time, noting each new beat as StateAhead(`lead`) shows it.
auto FeedNotingBeats(engine::BeatTracker& tracker,
                     const std::vector<float>& stereo,
                     double lead = 0.0) -> std::vector<SeenBeat>
{
    return FollowMusic(tracker, stereo, lead).beats;
}

/// How many of `beats` seen from 8 s on, up to the music's last beat, fell more than 30 ms from
/// `musicBeats`.
auto CountStrayBeats(const std::vector<SeenBeat>& beats, const std::vector<double>& musicBeats)
    -> int
{
    int stray = 0;

    for (const SeenBeat& beat : beats)
    {
        const bool counted = beat.seenAt >= 8.0 && beat.fellAt < musicBeats.back() + 0.1;
        const bool far = NearestClick(musicBeats, beat.fellAt) >= 0.03;
        stray += counted && far ? 1 : 0;
    }

    return stray;
}

/// The first kick after a gap of over 2 s: where a breakdown ends.
auto FindKickAfterBreakdown(const std::vector<double>& kicks) -> double
{
    for (size_t i = 1; i < kicks.size(); ++i)
    {
        if (kicks[i] - kicks[i - 1] > 2.0)
            return kicks[i];
    }

    return 0.0;
}

} // namespace

TEST_CASE(
    "beat tracker: click tracks at 90, 120 and 174 BPM give the tempo within 1 BPM after 8 s, "
    "and beats within 30 ms of the clicks",
    "[beat]")
{
    const double bpm = GENERATE(90.0, 120.0, 174.0);
    CAPTURE(bpm);
    const std::vector<double> clicks = SteadyClicks(bpm, 0.1, 16.0);
    engine::BeatTracker tracker;

    const auto beats = FeedNotingBeats(tracker, ClickTrack(clicks, 16.0));

    const engine::BeatState state = tracker.StateAhead(0.0);
    CHECK(state.locked);
    CHECK_THAT(state.bpm, WithinAbs(bpm, 1.0));

    int checked = 0;
    for (const SeenBeat& beat : beats)
    {
        if (beat.seenAt < 8.0)
            continue;

        CAPTURE(beat.fellAt);
        CHECK(beat.locked);
        CHECK(NearestClick(clicks, beat.fellAt) < 0.03);
        ++checked;
    }

    CHECK(checked >= static_cast<int>(7.0 * bpm / 60.0));
}

TEST_CASE("beat tracker: once locked, the lead moves each beat earlier by its value", "[beat]")
{
    const std::vector<double> clicks = SteadyClicks(120.0, 0.1, 12.0);
    const auto stereo = ClickTrack(clicks, 12.0);
    engine::BeatTracker onTime;
    engine::BeatTracker early;

    const auto onTimeBeats = FeedNotingBeats(onTime, stereo, 0.0);
    const auto earlyBeats = FeedNotingBeats(early, stereo, 0.05);

    int checked = 0;
    for (const SeenBeat& beat : earlyBeats)
    {
        if (beat.seenAt < 8.0)
            continue;

        CHECK(beat.locked);
        CHECK(NearestClick(clicks, beat.fellAt + 0.05) < 0.03);

        const auto match = std::ranges::find_if(onTimeBeats, [&](const SeenBeat& other) {
            return std::abs(other.fellAt - (beat.fellAt + 0.05)) < 0.002;
        });
        CHECK(match != onTimeBeats.end());
        ++checked;
    }

    CHECK(checked >= 7);
}

TEST_CASE("beat tracker: before it locks, each beat is an onset as it's heard", "[beat]")
{
    const std::vector<double> clicks = IrregularClicks(0.2, 8.0);
    engine::BeatTracker tracker;

    const auto beats = FeedNotingBeats(tracker, ClickTrack(clicks, 8.0), 0.05);

    CHECK_FALSE(tracker.StateAhead(0.0).locked);
    CHECK(beats.size() == clicks.size());

    for (const SeenBeat& beat : beats)
    {
        CAPTURE(beat.fellAt);
        CHECK_FALSE(beat.locked);
        CHECK(NearestClick(clicks, beat.fellAt) < 0.01);
        CHECK(beat.seenAt - beat.fellAt <
              0.04); // the pulse shows within a tick or two of the click
    }
}

TEST_CASE("beat tracker: when the beat is lost it unlocks and holds the last good tempo", "[beat]")
{
    std::vector<double> clicks = SteadyClicks(120.0, 0.1, 10.0);
    const std::vector<double> after = IrregularClicks(10.2, 20.0);
    clicks.insert(clicks.end(), after.begin(), after.end());
    engine::BeatTracker tracker;

    FeedNotingBeats(tracker, ClickTrack(clicks, 10.0));
    REQUIRE(tracker.StateAhead(0.0).locked);

    const auto rest = ClickTrack(clicks, 20.0);
    const std::vector<float> tail(rest.begin() + 10 * kRate * 2, rest.end());
    FeedNotingBeats(tracker, tail);

    const engine::BeatState state = tracker.StateAhead(0.0);
    CHECK_FALSE(state.locked);
    CHECK_THAT(state.bpm, WithinAbs(120.0, 1.0));
}

TEST_CASE("beat tracker: silence unlocks it, keeping the tempo; Reset forgets it", "[beat]")
{
    std::vector<float> stereo = ClickTrack(SteadyClicks(120.0, 0.1, 10.0), 10.0);
    stereo.resize(stereo.size() + 6 * kRate * 2, 0.f);
    engine::BeatTracker tracker;

    FeedNotingBeats(tracker, stereo);

    CHECK_FALSE(tracker.StateAhead(0.0).locked);
    CHECK_THAT(tracker.StateAhead(0.0).bpm, WithinAbs(120.0, 1.0));

    tracker.Reset();
    CHECK(tracker.StateAhead(0.0).bpm == 0.0);
    CHECK(tracker.SecondsHeard() == 0.0);
}

TEST_CASE("beat tracker: synthetic music with off-beat bass, syncopation, swing and noise locks "
          "within 8 s at its tempo, and its beats land within 30 ms of the music's",
          "[beat]")
{
    const std::string name = GENERATE("four-on-the-floor", "breakbeat", "half-time", "quiet");
    CAPTURE(name);
    test::Groove groove;
    REQUIRE(test::GrooveNamed(name, groove));
    const test::SyntheticSong song = test::PlayGroove(groove, 20.0);
    engine::BeatTracker tracker;

    const auto beats = FeedNotingBeats(tracker, song.stereo);

    const auto firstLocked = std::ranges::find_if(beats, &SeenBeat::locked);
    REQUIRE(firstLocked != beats.end());
    CHECK(firstLocked->seenAt < 8.0);

    const engine::BeatState state = tracker.StateAhead(0.0);
    CHECK(state.locked);
    CHECK_THAT(state.bpm, WithinAbs(groove.bpm, 1.0));

    int checked = 0;
    for (const SeenBeat& beat : beats)
    {
        if (beat.seenAt < 8.0)
            continue;

        CAPTURE(beat.fellAt);
        CHECK(beat.locked);
        CHECK(NearestClick(song.beats, beat.fellAt) < 0.03);
        ++checked;
    }

    CHECK(checked >= static_cast<int>(11.0 * groove.bpm / 60.0));
}

TEST_CASE("beat tracker: Eurodance at 132 locks within 8 s at its tempo within 0.5 BPM and stays "
          "locked, its beats within 30 ms of the music's",
          "[beat]")
{
    const test::Groove groove = test::Eurodance();
    const test::SyntheticSong song = test::PlayGroove(groove, 40.0);
    engine::BeatTracker tracker;

    const Following following = FollowMusic(tracker, song.stereo, 0.0, groove.bpm);

    REQUIRE_FALSE(following.locks.empty());
    CHECK(following.locks.front() < 8.0);
    CHECK(following.worstBpmError < 0.5);
    CHECK(following.unlocks.empty());
    CHECK(CountStrayBeats(following.beats, song.beats) == 0);
}

TEST_CASE("beat tracker: 90s trance at 138 locks within 8 s within 0.5 BPM; through a 31 s "
          "breakdown with no kick it keeps the tempo and the beats, and is locked again within "
          "4 s of the kick coming back",
          "[beat]")
{
    const test::SyntheticSong song = test::TranceWithBreakdown();
    const double kickBack = FindKickAfterBreakdown(song.kicks);
    REQUIRE(kickBack > 50.0);
    engine::BeatTracker tracker;

    const Following following = FollowMusic(tracker, song.stereo, 0.0, 138.0);

    REQUIRE_FALSE(following.locks.empty());
    CHECK(following.locks.front() < 8.0);
    CHECK(following.worstBpmError < 0.5);
    CHECK(following.unlocks.size() <= 1);
    CHECK(following.locks.back() < kickBack + 4.0);
    CHECK(tracker.StateAhead(0.0).locked);
    CHECK(CountStrayBeats(following.beats, song.beats) == 0);

    const auto beatsLocked = std::ranges::count_if(following.beats, [&](const SeenBeat& beat) {
        return beat.locked && beat.seenAt > kickBack + 4.0;
    });
    CHECK(beatsLocked >= static_cast<long>(20.0 * 138.0 / 60.0));
}

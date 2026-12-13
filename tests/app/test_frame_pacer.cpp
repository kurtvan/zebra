// FramePacer: smoke runs never wait on the display, a stalled display falls back to the timer
// (warning once), steady refreshes bring vsync back, and a frame just late for a refresh is
// still shown on it.

#include "app/FramePacer.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using Catch::Approx;
using gv::app::FramePacer;
using gv::app::FramePacingTimes;
using gv::app::FrameWait;
using gv::app::ShowOnPassedRefresh;

namespace {

/// Runs timer frames from `from` to `to`, one every 1/60 s, the display refreshing or not.
auto RunTimerFrames(FramePacer& pacer, double from, double to, bool displayRefreshes) -> double
{
    double now = from;

    while (now < to)
    {
        pacer.NoteTimerFrame(displayRefreshes, now);
        now += 1.0 / 60.0;
    }

    return now;
}

/// A pacer that waited for the display at 1 s and got no refresh.
auto StalledPacer() -> FramePacer
{
    FramePacer pacer(true);
    pacer.NoteRefreshWait(false, 1.0);
    return pacer;
}

} // namespace

TEST_CASE("Smoke runs pace on the timer and never wait on the display", "[frame-pacer]")
{
    FramePacer pacer(false);

    REQUIRE(pacer.NextWait() == FrameWait::Timer);

    RunTimerFrames(pacer, 0.0, 5.0, true);

    CHECK(pacer.NextWait() == FrameWait::Timer);
    CHECK_FALSE(pacer.TakeLinkRestart(10.0));
    CHECK_FALSE(pacer.TakeFirstStall());
}

TEST_CASE("Live frames wait for the display while it refreshes", "[frame-pacer]")
{
    FramePacer pacer(true);

    for (int frame = 0; frame < 100; ++frame)
        pacer.NoteRefreshWait(true, frame / 60.0);

    CHECK(pacer.NextWait() == FrameWait::DisplayRefresh);
    CHECK_FALSE(pacer.TakeFirstStall());
}

TEST_CASE("A display that stops refreshing moves frames to the timer", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    CHECK(pacer.NextWait() == FrameWait::Timer);
}

TEST_CASE("The stall warning is given once, however often the display stalls", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    CHECK(pacer.TakeFirstStall());
    CHECK_FALSE(pacer.TakeFirstStall());

    const double resumedAt = RunTimerFrames(pacer, 1.0, 2.0, true);
    REQUIRE(pacer.NextWait() == FrameWait::DisplayRefresh);

    pacer.NoteRefreshWait(false, resumedAt);

    CHECK(pacer.NextWait() == FrameWait::Timer);
    CHECK_FALSE(pacer.TakeFirstStall());
}

TEST_CASE("Steady refreshes bring vsync back", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    RunTimerFrames(pacer, 1.0, 1.4, true);
    CHECK(pacer.NextWait() == FrameWait::Timer);

    RunTimerFrames(pacer, 1.4, 1.6, true);
    CHECK(pacer.NextWait() == FrameWait::DisplayRefresh);
    CHECK(pacer.TakeVsyncResumed());
    CHECK_FALSE(pacer.TakeVsyncResumed());
}

TEST_CASE("A missed refresh now and then doesn't stop vsync coming back", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();
    double now = 1.0;

    for (int frame = 0; frame < 40; ++frame)
    {
        const bool timerRanAheadOfRefresh = frame % 5 == 4;
        pacer.NoteTimerFrame(!timerRanAheadOfRefresh, now);
        now += 1.0 / 60.0;
    }

    CHECK(pacer.NextWait() == FrameWait::DisplayRefresh);
}

TEST_CASE("A gap in refreshes starts the wait for steadiness over", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    double now = RunTimerFrames(pacer, 1.0, 1.4, true);
    now = RunTimerFrames(pacer, now, now + 0.3, false);
    RunTimerFrames(pacer, now, now + 0.4, true);

    CHECK(pacer.NextWait() == FrameWait::Timer);
}

TEST_CASE("While stalled, the display link is restarted every two seconds", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    CHECK_FALSE(pacer.TakeLinkRestart(2.0));
    CHECK(pacer.TakeLinkRestart(3.0));
    CHECK_FALSE(pacer.TakeLinkRestart(4.0));
    CHECK(pacer.TakeLinkRestart(5.1));
}

TEST_CASE("The display link isn't restarted while refreshes are coming back", "[frame-pacer]")
{
    FramePacer pacer = StalledPacer();

    RunTimerFrames(pacer, 2.9, 3.0, true);

    CHECK_FALSE(pacer.TakeLinkRestart(3.0));
}

TEST_CASE("Timer frames are 1/60 s apart, and a late frame doesn't make the next hurry",
          "[frame-pacer]")
{
    FramePacer pacer(false);

    const double first = pacer.NextTimerDeadline(10.0);
    const double second = pacer.NextTimerDeadline(10.001);
    const double afterLateFrame = pacer.NextTimerDeadline(11.0);
    const double next = pacer.NextTimerDeadline(11.001);

    CHECK(first == Approx(10.0));
    CHECK(second == Approx(10.0 + 1.0 / 60.0));
    CHECK(afterLateFrame == Approx(11.0));
    CHECK(next == Approx(11.0 + 1.0 / 60.0));
}

TEST_CASE("a frame finished just after a refresh ticked is shown on it, a later one waits")
{
    const FramePacingTimes times;

    CHECK(ShowOnPassedRefresh(true, 0.001, times.swapInTimeFor));
    CHECK_FALSE(ShowOnPassedRefresh(true, 0.010, times.swapInTimeFor));  // too late: next refresh
    CHECK_FALSE(ShowOnPassedRefresh(false, 0.001, times.swapInTimeFor)); // a frame used it already
}

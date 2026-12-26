// io::VideoPlayhead: where a video is when it plays against a clock (renders). Start, speed, pause, loop, holding the
// last frame and restarting, as live playback does them.

#include "io/VideoPlayhead.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

using gv::io::VideoPlayhead;
using Catch::Approx;

namespace {

/// A 2 s video, playing from `start` at `speed` from clock time 0.
auto Playing(double start, double speed, bool loop = true) -> VideoPlayhead
{
    VideoPlayhead playhead;
    playhead.SetDuration(2.0, 0.0);
    playhead.SetStart(start, 0.0);
    playhead.SetSpeed(speed, 0.0);
    playhead.SetLoop(loop, 0.0);
    playhead.SetActive(true, 0.0);
    return playhead;
}

} // namespace

TEST_CASE("a playing video moves with the clock at its speed, from its start point", "[video]")
{
    const VideoPlayhead normal = Playing(0.0, 1.0);
    CHECK(normal.PositionAt(0.0) == 0.0);
    CHECK(normal.PositionAt(0.5) == Approx(0.5));
    const VideoPlayhead fast = Playing(0.25, 2.0);
    CHECK(fast.PositionAt(0.0) == 0.25);
    CHECK(fast.PositionAt(0.5) == Approx(1.25));
}

TEST_CASE("a looping video goes back to its start point at the end", "[video]")
{
    const VideoPlayhead playhead = Playing(0.5, 2.0);
    CHECK(playhead.PositionAt(0.7) == Approx(1.9));
    CHECK(playhead.PositionAt(0.75) == Approx(0.5)); // reached 2.0: back to the start point
    CHECK(playhead.PositionAt(1.0) == Approx(1.0));
    CHECK(playhead.PositionAt(10.0) == Approx(1.0)); // 20 s of video later: 13 loops of 1.5 s, and 0.5 s
}

TEST_CASE("a looping video starts over on time when a frame's time is a hair short", "[video]")
{
    const VideoPlayhead playhead = Playing(0.5, 1.0);
    const double hair = 1e-12;
    CHECK(playhead.PositionAt(1.5 - hair) == Approx(0.5));
    CHECK(playhead.PositionAt(3.0 - hair) == Approx(0.5));    // the second time round
    CHECK(playhead.PositionAt(1.5 - 0.001) == Approx(1.999)); // a real moment before it
}

TEST_CASE("a video that doesn't loop holds its end until it loops or restarts", "[video]")
{
    VideoPlayhead playhead = Playing(0.0, 1.0, false);
    CHECK(playhead.PositionAt(3.0) == 2.0);
    CHECK(playhead.HasEnded(3.0));
    playhead.SetLoop(true, 3.0); // held: starts again
    CHECK(playhead.PositionAt(3.5) == Approx(0.5));

    playhead.SetLoop(false, 3.5);
    playhead.Restart(4.0);
    CHECK_FALSE(playhead.HasEnded(4.0));
    CHECK(playhead.PositionAt(4.25) == Approx(0.25));
}

TEST_CASE("a paused video keeps its place, and a new speed carries on from there", "[video]")
{
    VideoPlayhead playhead = Playing(0.0, 1.0);
    playhead.SetActive(false, 0.5);
    CHECK(playhead.PositionAt(1.5) == Approx(0.5)); // another scene showed meanwhile
    playhead.SetActive(true, 1.5);
    playhead.SetSpeed(2.0, 1.5);
    CHECK(playhead.PositionAt(1.75) == Approx(1.0));
}

TEST_CASE("moving the start point jumps there; a start past the end plays from the beginning", "[video]")
{
    VideoPlayhead playhead = Playing(0.0, 1.0);
    playhead.SetStart(1.5, 1.0);
    CHECK(playhead.PositionAt(1.0) == Approx(1.5));
    playhead.SetStart(5.0, 2.0);
    CHECK(playhead.PositionAt(2.0) == 0.0);
}

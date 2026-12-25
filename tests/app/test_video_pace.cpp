// VideoPace: a video that shows far fewer new frames than it has is behind.

#include "app/VideoPace.hpp"

#include <catch2/catch_test_macros.hpp>

using gv::app::VideoPace;

namespace {

/// Counts `seconds` of 60 ticks a second of a video of `fps` that shows `shownFps`.
struct PlayedVideo {
    void Play(double seconds, double fps, double shownFps, bool playing = true)
    {
        const double end = now + seconds;

        for (; now < end; now += 1.0 / 60.0)
        {
            shown += playing ? shownFps / 60.0 : 0.0;
            pace.Count(playing, static_cast<long long>(shown), fps, now);
        }
    }

    VideoPace pace;
    double now{100.0};
    double shown{0.0};
};

} // namespace

TEST_CASE("video pace: one that shows most of its frames keeps up")
{
    PlayedVideo video;
    video.Play(5.0, 60.0, 52.0);
    CHECK_FALSE(video.pace.IsBehind());

    video.Play(5.0, 30.0, 30.0);
    CHECK_FALSE(video.pace.IsBehind());

    video.Play(5.0, 120.0, 58.0); // more than there are ticks to show them in
    CHECK_FALSE(video.pace.IsBehind());
}

TEST_CASE("video pace: one that shows few of its frames is behind until it catches up or stops")
{
    PlayedVideo video;
    video.Play(3.0, 60.0, 25.0);
    CHECK_FALSE(video.pace.IsBehind()); // too soon to tell

    video.Play(3.0, 60.0, 25.0);
    CHECK(video.pace.IsBehind());
    CHECK(static_cast<int>(video.pace.ShownFps() + 0.5) == 25);

    SECTION("it catches up")
    {
        video.Play(4.5, 60.0, 60.0);
        CHECK_FALSE(video.pace.IsBehind());
    }

    SECTION("it stops")
    {
        video.Play(0.1, 60.0, 0.0, false);
        CHECK_FALSE(video.pace.IsBehind());
    }
}

TEST_CASE("video pace: with no known frame rate, it's never behind")
{
    PlayedVideo video;
    video.Play(5.0, 0.0, 0.0);
    CHECK_FALSE(video.pace.IsBehind());
}

TEST_CASE("video pace: one whose speed keeps moving is measured too")
{
    PlayedVideo video;

    for (int wave = 0; wave < 60; ++wave)
    {
        video.Play(0.05, 60.0, 20.0);
        video.Play(0.05, 50.0, 20.0);
    }

    CHECK(video.pace.IsBehind());
}

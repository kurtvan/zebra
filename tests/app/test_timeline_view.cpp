#include "app/TimelineView.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <vector>

using Catch::Approx;
using gv::app::LaneAt;
using gv::app::LaneTarget;
using gv::app::SnapClipStart;
using gv::app::TimelineView;

TEST_CASE("Timeline view maps time to pixels and back at any zoom")
{
    for (const double zoom : {2.0, 40.0, 1000.0})
    {
        const TimelineView view{12.5, zoom};
        CHECK(view.ToX(12.5) == Approx(0.0));
        CHECK(view.ToX(13.5) == Approx(zoom));
        CHECK(view.ToSeconds(view.ToX(80.25)) == Approx(80.25));
    }
}

TEST_CASE("Timeline zoom keeps the time under the pointer, clamps, and never shows time before 0")
{
    const TimelineView view{10.0, 40.0};
    const auto zoomed = gv::app::ZoomAt(view, 200.0, 2.0);
    CHECK(zoomed.pixelsPerSecond == Approx(80.0));
    CHECK(zoomed.ToSeconds(200.0) == Approx(view.ToSeconds(200.0)));

    CHECK(gv::app::ZoomAt(view, 0.0, 1e9).pixelsPerSecond == Approx(gv::app::kTimelineMaxZoom));
    CHECK(gv::app::ZoomAt(view, 0.0, 1e-9).pixelsPerSecond == Approx(gv::app::kTimelineMinZoom));
    CHECK(gv::app::ZoomAt(TimelineView{1.0, 40.0}, 400.0, 0.1).start == 0.0); // zooming out near the start
}

TEST_CASE("Timeline ruler picks a round step that fits, and labels minutes and seconds")
{
    CHECK(gv::app::RulerStep(40.0) == 2.0);    // 1 s is 40 px: too tight for 64
    CHECK(gv::app::RulerStep(1000.0) == 0.1);
    CHECK(gv::app::RulerStep(2.0) == 60.0);
    CHECK(gv::app::FormatTime(65.0) == "1:05");
    CHECK(gv::app::FormatTime(65.5, 0.5) == "1:05.5");
    CHECK(gv::app::FormatTime(0.0) == "0:00");
}

TEST_CASE("Timeline drop target: the lane under the pointer, or a new track below the lanes")
{
    const TimelineView view{5.0, 10.0};
    CHECK(LaneAt(view, 100.0, 10.0, 50.0, 3) == LaneTarget{0, 15.0});
    CHECK(LaneAt(view, 0.0, 120.0, 50.0, 3) == LaneTarget{2, 5.0});
    CHECK(LaneAt(view, 0.0, 150.0, 50.0, 3) == LaneTarget{-1, 5.0}); // below the last lane
    CHECK(LaneAt(view, 0.0, 10.0, 50.0, 0).track == -1);            // no lanes yet
    CHECK(LaneAt(view, -200.0, -5.0, 50.0, 3) == LaneTarget{0, 0.0}); // left of time 0, above the lanes
}

TEST_CASE("Timeline clips snap their start or end to edges, seconds or beats")
{
    const std::vector<double> edges{10.0, 20.0};
    // The end (start + 3) lands near the edge at 10.
    CHECK(SnapClipStart(7.05, 3.0, edges, 0.0, 0.1) == Approx(7.0));
    // The start lands near the edge at 20.
    CHECK(SnapClipStart(20.08, 3.0, edges, 0.0, 0.1) == Approx(20.0));
    // No edge near: the nearest whole second.
    CHECK(SnapClipStart(4.96, 2.5, edges, 0.0, 0.1) == Approx(5.0));
    // Out of reach of everything: unchanged.
    CHECK(SnapClipStart(4.3, 2.5, edges, 0.0, 0.1) == Approx(4.3));
    // At 120 BPM beats are half a second apart: snaps to the beat at 4.5 when near it.
    CHECK(SnapClipStart(4.47, 2.0, {}, 120.0, 0.1) == Approx(4.5));
    CHECK(SnapClipStart(4.3, 2.0, {}, 120.0, 0.1) == Approx(4.3));
    // Never before 0.
    CHECK(SnapClipStart(0.02, 1.0, {}, 0.0, 0.1) == 0.0);
}

TEST_CASE("Timeline waveform peaks summarise runs of frames")
{
    // Four stereo frames: loudest per pair of frames, from either channel.
    const std::vector<float> stereo{0.1f, -0.2f, 0.05f, 0.f, 0.f, 0.9f, -0.3f, 0.1f};
    const auto peaks = gv::app::BuildPeaks(stereo, 2);
    REQUIRE(peaks.size() == 2);
    CHECK(peaks[0] == Approx(0.2f));
    CHECK(peaks[1] == Approx(0.9f));
    CHECK(gv::app::PeakBetween(peaks, 0.0, 0.5) == Approx(0.2f));
    CHECK(gv::app::PeakBetween(peaks, 0.5, 2.0) == Approx(0.9f));
    CHECK(gv::app::PeakBetween(peaks, 5.0, 6.0) == 0.f);
}

TEST_CASE("Timeline clip length and audio file types")
{
    gv::model::Clip clip;
    clip.trimIn = 1.0;
    clip.trimOut = 2.0;
    CHECK(gv::app::ClipSeconds(clip, 10.0) == Approx(7.0));
    CHECK(gv::app::ClipSeconds(clip, 2.0) == 0.0);
    CHECK(gv::app::IsTimelineAudio("/a/Song.WAV"));
    CHECK(gv::app::IsTimelineAudio("stem.flac"));
    CHECK_FALSE(gv::app::IsTimelineAudio("clip.mp4"));
    CHECK_FALSE(gv::app::IsTimelineAudio("preset.milk"));
}

TEST_CASE("Timeline trims: the left edge keeps the audio in place, both stop at the file's ends")
{
    gv::model::Clip clip;
    clip.start = 10.0; // a 6 s file, untrimmed: 10..16
    const auto left = gv::app::TrimEdgeTo(clip, 6.0, true, 12.0);
    CHECK(left.start == Approx(12.0));
    CHECK(left.trimIn == Approx(2.0));
    CHECK(gv::app::TrimEdgeTo(left, 6.0, true, 5.0).start == Approx(10.0)); // back out, no further than the file
    CHECK(gv::app::TrimEdgeTo(left, 6.0, true, 5.0).trimIn == Approx(0.0));
    CHECK(gv::app::TrimEdgeTo(clip, 6.0, true, 99.0).start == Approx(15.95)); // keeps a sliver

    const auto right = gv::app::TrimEdgeTo(clip, 6.0, false, 14.5);
    CHECK(right.trimOut == Approx(1.5));
    CHECK(right.start == 10.0);
    CHECK(gv::app::TrimEdgeTo(right, 6.0, false, 30.0).trimOut == Approx(0.0));
    CHECK(gv::app::TrimEdgeTo(left, 6.0, false, 0.0).trimOut == Approx(6.0 - 2.0 - 0.05)); // keeps a sliver after the left trim
}

TEST_CASE("Space plays the timeline from anywhere, except while typing")
{
    CHECK(gv::app::SpaceTogglesPlay(true, false));
    CHECK_FALSE(gv::app::SpaceTogglesPlay(true, true)); // a text field gets the space
    CHECK_FALSE(gv::app::SpaceTogglesPlay(false, false));
}

TEST_CASE("Timeline cue markers: the one under the pointer, the later on top")
{
    const TimelineView view{0.0, 10.0}; // 10 pixels a second
    const std::vector<gv::model::SceneCue> cues = {{1.0, "a"}, {5.0, "b"}, {6.0, "c"}};
    CHECK(gv::app::CueAt(view, cues, 0.0) == -1);
    CHECK(gv::app::CueAt(view, cues, 5.0) == 0);  // the grip before the flag at 10
    CHECK(gv::app::CueAt(view, cues, 30.0) == 0); // its label
    CHECK(gv::app::CueAt(view, cues, 52.0) == 1); // b's grip starts at 44, c's at 54
    CHECK(gv::app::CueAt(view, cues, 65.0) == 2); // b's label is under c's marker
    CHECK(gv::app::CueAt(view, cues, 151.0) == -1);
    CHECK(gv::app::CueAt(view, {}, 10.0) == -1);
}

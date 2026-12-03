// The render dialog's arithmetic (app/RenderChoices.hpp): the default Length, which part of the timeline renders,
// which tracks the video's sound leaves out, and the time left.

#include "app/RenderChoices.hpp"

#include <catch2/catch_test_macros.hpp>

using namespace gv;

TEST_CASE("a render's Length defaults to the timeline's, or 30 s when it's empty")
{
    CHECK(app::DefaultRenderSeconds(95.5) == 95.5);
    CHECK(app::DefaultRenderSeconds(0.0) == 30.0);
}

TEST_CASE("a render covers the loop region when chosen and set, else Length from the start")
{
    app::RenderChoices choices;
    choices.seconds = 42.0;
    CHECK(app::ChosenRenderSpan(choices, 10.0, 20.0).start == 0.0);
    CHECK(app::ChosenRenderSpan(choices, 10.0, 20.0).seconds == 42.0);
    choices.loopRegion = true;
    CHECK(app::ChosenRenderSpan(choices, 10.0, 20.0).start == 10.0);
    CHECK(app::ChosenRenderSpan(choices, 10.0, 20.0).seconds == 10.0);
    // No loop region set: the whole timeline after all.
    CHECK(app::ChosenRenderSpan(choices, 0.0, 0.0).start == 0.0);
    CHECK(app::ChosenRenderSpan(choices, 0.0, 0.0).seconds == 42.0);
}

TEST_CASE("the render dialog names the tracks left out of the video's sound, and why")
{
    model::Timeline timeline;
    model::AddTrack(timeline, "Drums");
    model::AddTrack(timeline, "Stems");
    model::AddTrack(timeline, "Bass");
    CHECK(app::TracksLeftOutOfRender(timeline).empty());
    timeline.tracks[0].mute = true;
    timeline.tracks[1].inMix = false;
    CHECK(app::TracksLeftOutOfRender(timeline) == std::vector<std::string>{"Drums (muted)", "Stems (In mix off)"});
    timeline.tracks[0].mute = false;
    timeline.tracks[2].solo = true;
    CHECK(app::TracksLeftOutOfRender(timeline) == std::vector<std::string>{"Drums (another track is solo)", "Stems (In mix off)"});
}

TEST_CASE("a render's time left follows its pace so far")
{
    CHECK(app::RenderTimeLeftText({2, 100, 1.0}) == "Working out the time left…");
    CHECK(app::RenderTimeLeftText({50, 100, 10.0}) == "About 10 s left");
    CHECK(app::RenderTimeLeftText({10, 100, 10.0}) == "About 1 min 30 s left");
    CHECK(app::RenderTimeLeftText({100, 100, 10.0}) == "About 0 s left");
}

// The render dialog's arithmetic (app/RenderChoices.hpp): the default Length, which part of the timeline renders,
// which tracks the video's sound leaves out, the time left, and the choices settings.json remembers.

#include "app/RenderChoices.hpp"

#include <catch2/catch_test_macros.hpp>

#include <filesystem>
#include <fstream>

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

TEST_CASE("the render dialog names the missing files of the scenes the video shows")
{
    model::Performance show;
    show.scenes.resize(3);

    for (size_t scene = 0; scene < show.scenes.size(); ++scene)
    {
        const std::string id = std::to_string(scene);
        show.scenes[scene].id = id;
        show.scenes[scene].missingFiles = {{"/shared.mov", "/" + id + ".png"}, {"/shared.mov"}};
    }

    using Files = std::vector<std::filesystem::path>;
    CHECK(app::FilesMissingInRender(show, 1) == Files{"/shared.mov", "/1.png"});

    show.timeline.cues = {{4.0, "2"}};
    CHECK(app::FilesMissingInRender(show, 1) == Files{"/shared.mov", "/1.png", "/2.png"});
}

TEST_CASE("a render's time left follows its pace so far")
{
    CHECK(app::RenderTimeLeftText({2, 100, 1.0}) == "Working out the time left…");
    CHECK(app::RenderTimeLeftText({50, 100, 10.0}) == "About 10 s left");
    CHECK(app::RenderTimeLeftText({10, 100, 10.0}) == "About 1 min 30 s left");
    CHECK(app::RenderTimeLeftText({100, 100, 10.0}) == "About 0 s left");
}

TEST_CASE("the render dialog starts from the last render's frame rate, codec and quality")
{
    app::RenderChoices last;
    last.fps = 60;
    last.codec = app::RenderCodec::Hevc;
    last.quality = app::RenderQuality::Best;

    const auto remembered = app::RememberRender(last, "/Users/me/Movies/renders");
    CHECK(remembered.codec == "hevc");
    CHECK(remembered.quality == "best");
    CHECK(remembered.folder == "/Users/me/Movies/renders");

    const auto next = app::RememberedChoices(remembered, 95.0);
    CHECK(next.fps == 60);
    CHECK(next.codec == app::RenderCodec::Hevc);
    CHECK(next.quality == app::RenderQuality::Best);
    CHECK(next.seconds == 95.0);
    CHECK_FALSE(next.loopRegion);
}

TEST_CASE("unknown remembered render choices fall back to the defaults")
{
    const app::RememberedRender odd{.fps = 24, .codec = "prores", .quality = "ultra", .folder = {}};

    const auto choices = app::RememberedChoices(odd, 30.0);
    CHECK(choices.fps == 30);
    CHECK(choices.codec == app::RenderCodec::H264);
    CHECK(choices.quality == app::RenderQuality::High);
}

TEST_CASE(
    "Settings: the render choices and folder survive a save and load; older files use defaults")
{
    const auto dir = std::filesystem::temp_directory_path() / "gv_test_render_settings";
    std::filesystem::create_directories(dir);
    const auto file = dir / "settings.json";

    app::Settings settings;
    settings.render = {.fps = 60, .codec = "hevc", .quality = "good", .folder = "/Videos/out"};
    REQUIRE(settings.Save(file).empty());
    CHECK(app::Settings::Load(file).render == settings.render);

    std::ofstream(file) << R"({"gain": 1.5})";
    CHECK(app::Settings::Load(file).render == app::RememberedRender{});

    std::filesystem::remove_all(dir);
}

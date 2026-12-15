#include "io/VideoFrames.hpp"
#include "io/VideoProbe.hpp"
#include "thumbnails/SlotPlan.hpp"
#include "thumbnails/Tiles.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace gv::thumbnails;
using Ids = std::vector<std::string>;

TEST_CASE("TileRequest: presets, videos and shaders all get a live tile")
{
    const auto preset = TileRequest("/lib/a.milk", "preset", "1:2", false, false);
    const auto video = TileRequest("/lib/b.mp4", "video", "3:4", false, false);
    const auto shader = TileRequest("/lib/c.fs", "shader", "5:6", false, false);
    REQUIRE(preset);
    REQUIRE(video);
    REQUIRE(shader);
    CHECK(preset->preview == Preview::Preset);
    CHECK(video->preview == Preview::Video);
    CHECK(shader->preview == Preview::Shader);
    CHECK(video->path == "/lib/b.mp4");
    CHECK(video->version == "3:4");

    // They're planned like any other tile: made while wanted, kept paused while too small, dropped when gone.
    const Ids live{preset->id, video->id};
    const Ids kept{shader->id};
    CHECK(PlanSlots({}, live, kept).create == Ids{"/lib/a.milk", "/lib/b.mp4", "/lib/c.fs"});
    const auto plan = PlanSlots({{"/lib/b.mp4", true}, {"/lib/c.fs", true}}, {}, kept);
    CHECK(plan.stop == Ids{"/lib/c.fs"});
    CHECK(plan.destroy == Ids{"/lib/b.mp4"});
}

TEST_CASE("TileRequest: no tile for a missing file or a type without previews")
{
    CHECK_FALSE(TileRequest("/lib/b.mp4", "video", "", true, false));
    CHECK_FALSE(TileRequest("/lib/x.txt", "text", "", false, false));
}

TEST_CASE("TileRequest: only a hovered video plays")
{
    CHECK(TileRequest("/lib/b.mp4", "video", "", false, true)->playing);
    CHECK_FALSE(TileRequest("/lib/b.mp4", "video", "", false, false)->playing);
    CHECK_FALSE(TileRequest("/lib/c.fs", "shader", "", false, true)->playing);
}

TEST_CASE("TileRequest: Library presets are stills, and only the hovered one plays")
{
    const auto resting = TileRequest("/lib/a.milk", "preset", "", false, false);
    const auto hovered = TileRequest("/lib/a.milk", "preset", "", false, true);
    CHECK(resting->stillOnly);
    CHECK_FALSE(resting->playing);
    CHECK(hovered->playing);
    CHECK_FALSE(TileRequest("/lib/b.mp4", "video", "", false, false)->stillOnly);
}

TEST_CASE("PresetNeedsInstance: a still with a picture runs nothing until it is hovered")
{
    CHECK(PresetNeedsInstance(false, false, true)); // the canvas keeps its previews live
    CHECK_FALSE(PresetNeedsInstance(true, false, true));
    CHECK(PresetNeedsInstance(true, false, false)); // no picture yet: make one
    CHECK(PresetNeedsInstance(true, true, true));   // hovered: play
}

TEST_CASE("PresetRefresh: a playing tile redraws smoothly, a resting one once a second")
{
    CHECK(PresetRefresh(true) < PresetRefresh(false));
}

TEST_CASE("PosterSeconds: the poster frame comes from past the start, inside the video")
{
    for (const double duration : {0.5, 2.0, 10.0, 600.0})
    {
        CHECK(PosterSeconds(duration) > 0.0);
        CHECK(PosterSeconds(duration) < duration);
    }
    CHECK(PosterSeconds(600.0) <= 3.0); // a long video doesn't wait for a scene far in
    CHECK(PosterSeconds(0.0) > 0.0);    // length unknown
}

TEST_CASE("VideoFrames: the poster frame is read from past the start, scaled to the tile")
{
    const std::string file = std::string(GV_TEST_FIXTURES_DIR) + "/video/two-seconds.mp4";
    const double poster = PosterSeconds(gv::io::VideoSeconds(file));
    REQUIRE(poster > 0.25);
    auto frames = gv::io::OpenVideoFrames(file, poster, 160, 90);
    REQUIRE(frames != nullptr);
    std::vector<std::uint8_t> pixels;
    const auto seconds = frames->Next(pixels);
    REQUIRE(seconds);
    CHECK(*seconds >= poster - 0.1);
    CHECK(pixels.size() == 160u * 90u * 4u);

    CHECK(gv::io::OpenVideoFrames(std::string(GV_TEST_FIXTURES_DIR) + "/video/nope.mp4", 0.0, 160, 90) == nullptr);
}

TEST_CASE("Placeholder: a tile that can't be previewed says why in plain words")
{
    CHECK(std::string(Placeholder(Preview::Shader, TileState::Broken)) == "won't compile");
    CHECK(std::string(Placeholder(Preview::Video, TileState::Broken)) == "can't play");
    CHECK(std::string(Placeholder(Preview::Preset, TileState::Broken)) == "can't load");
    CHECK(std::string(Placeholder(Preview::Shader, TileState::Loading)) == "...");
}

TEST_CASE("ShaderRefresh: cheap shaders redraw often, costly ones once a second, too slow ones stay still")
{
    CHECK(ShaderRefresh(0.5) == std::chrono::milliseconds(100));
    CHECK(ShaderRefresh(10.0) == std::chrono::milliseconds(1000));
    CHECK_FALSE(ShaderRefresh(80.0));
}

TEST_CASE("TourTileIndex: a scripted tour hovers one tile a second and wraps round")
{
    CHECK(TourTileIndex(0.4, 3) == 0);
    CHECK(TourTileIndex(1.2, 3) == 1);
    CHECK(TourTileIndex(3.9, 3) == 0);
    CHECK(TourTileIndex(5.0, 0) == 0);
}

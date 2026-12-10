// The render dialog's presets (app/RenderPresets.hpp): their sizes and frame rates, which one the
// show matches, and when one is refused.

#include "app/RenderPresets.hpp"

#include <catch2/catch_test_macros.hpp>

#include <string>

using namespace gv;

namespace {

auto PresetNamed(const std::string& name) -> const app::RenderPreset&
{
    for (const auto& preset : app::kRenderPresets)
    {
        if (preset.name == name)
            return preset;
    }
    FAIL("no preset named " << name);
    return app::kRenderPresets[0];
}

} // namespace

TEST_CASE("a phone video is 1080 x 1920 at 30 fps, YouTube 1080p60 and 4K as their names say")
{
    const auto& phone = PresetNamed("Phone vertical");
    CHECK(app::CanvasForPreset(phone) ==
          model::Canvas{.matchScreen = false, .width = 1080, .height = 1920});
    CHECK(phone.fps == 30);

    const auto& youtube = PresetNamed("YouTube 1080p60");
    CHECK(app::CanvasForPreset(youtube) ==
          model::Canvas{.matchScreen = false, .width = 1920, .height = 1080});
    CHECK(youtube.fps == 60);

    const auto& uhd = PresetNamed("4K");
    CHECK(app::CanvasForPreset(uhd) ==
          model::Canvas{.matchScreen = false, .width = 3840, .height = 2160});
}

TEST_CASE("a preset matches a show with its fixed canvas and frame rate only")
{
    const auto& phone = PresetNamed("Phone vertical");
    const model::Canvas phoneCanvas{.matchScreen = false, .width = 1080, .height = 1920};

    CHECK(app::MatchesRenderPreset(phone, phoneCanvas, 30));
    CHECK_FALSE(app::MatchesRenderPreset(phone, phoneCanvas, 60));
    CHECK_FALSE(app::MatchesRenderPreset(phone, model::Canvas{}, 30)); // Match screen
}

TEST_CASE("every preset fits the canvas limits; one too big for the graphics is refused in words")
{
    for (const auto& preset : app::kRenderPresets)
        CHECK(app::RenderPresetRefusal(preset, 16384).empty());

    const auto& uhd = PresetNamed("4K");
    CHECK(app::RenderPresetRefusal(uhd, 0).empty()); // not known: allowed
    CHECK(app::RenderPresetRefusal(uhd, 2048) ==
          "4K needs pictures 3840 pixels across, but this Mac's graphics can draw at most 2048.");
    CHECK(app::RenderPresetRefusal(PresetNamed("Phone vertical"), 2048).empty());
}

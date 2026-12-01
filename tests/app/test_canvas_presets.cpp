#include "app/CanvasPresets.hpp"
#include "model/Performance.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <iterator>
#include <string>

using gv::app::CanvasPreset;
using gv::app::kCanvasPresets;

TEST_CASE("canvas presets: a vertical phone canvas is one click away")
{
    const auto vertical = std::find_if(std::begin(kCanvasPresets), std::end(kCanvasPresets),
                                       [](const CanvasPreset& preset) { return std::string(preset.label).find("vertical") != std::string::npos; });
    REQUIRE(vertical != std::end(kCanvasPresets));
    CHECK(vertical->width == 1080);
    CHECK(vertical->height == 1920);
}

TEST_CASE("canvas presets: every preset is a size the show accepts, offered once")
{
    for (const auto& preset : kCanvasPresets)
    {
        INFO(preset.label);
        CHECK(preset.width >= gv::model::kMinCanvasSize);
        CHECK(preset.width <= gv::model::kMaxCanvasSize);
        CHECK(preset.height >= gv::model::kMinCanvasSize);
        CHECK(preset.height <= gv::model::kMaxCanvasSize);
        CHECK(preset.width % 2 == 0);
        CHECK(preset.height % 2 == 0);
        const auto same = std::count_if(std::begin(kCanvasPresets), std::end(kCanvasPresets), [&](const CanvasPreset& other) {
            return other.width == preset.width && other.height == preset.height;
        });
        CHECK(same == 1);
    }
}

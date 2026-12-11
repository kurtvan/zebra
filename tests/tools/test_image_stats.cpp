// The snapshot stats tool answers "is this picture blank or black?" with numbers.

#include "ImageStats.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <cstdint>
#include <vector>

using gv::tools::MeasureGrid;
using gv::tools::MeasureImage;

namespace {

auto MakePicture(int width, int height, std::uint8_t red, std::uint8_t green, std::uint8_t blue)
    -> std::vector<std::uint8_t>
{
    std::vector<std::uint8_t> rgb;
    for (int pixel = 0; pixel < width * height; ++pixel)
        rgb.insert(rgb.end(), {red, green, blue});
    return rgb;
}

} // namespace

TEST_CASE("a black frame is almost entirely near-black")
{
    const auto stats = MeasureImage(MakePicture(8, 4, 0, 0, 0), 8, 4);

    CHECK(stats.width == 8);
    CHECK(stats.height == 4);
    CHECK(stats.nearBlackShare == Catch::Approx(1.0));
    CHECK(stats.meanBrightness == Catch::Approx(0.0));
}

TEST_CASE("a lit picture with detail is not near-black")
{
    // Left half white, right half black: mean about 128, wide spread, half near-black.
    auto rgb = MakePicture(8, 4, 0, 0, 0);
    for (int y = 0; y < 4; ++y)
        for (int x = 0; x < 4; ++x)
            rgb[static_cast<std::size_t>(y * 8 + x) * 3] = rgb[static_cast<std::size_t>(y * 8 + x) * 3 + 1] =
                rgb[static_cast<std::size_t>(y * 8 + x) * 3 + 2] = 255;

    const auto stats = MeasureImage(rgb, 8, 4);

    CHECK(stats.meanBrightness == Catch::Approx(127.5).margin(1));
    CHECK(stats.brightnessSpread > 100);
    CHECK(stats.nearBlackShare == Catch::Approx(0.5));
}

TEST_CASE("the grid reports each cell's mean colour")
{
    auto rgb = MakePicture(4, 2, 0, 0, 0);
    for (int y = 0; y < 2; ++y)
        for (int x = 2; x < 4; ++x)
            rgb[static_cast<std::size_t>(y * 4 + x) * 3] = 200; // right half red

    const auto cells = MeasureGrid(rgb, 4, 2, 2, 1);

    REQUIRE(cells.size() == 2);
    CHECK(cells[0].red == 0);
    CHECK(cells[1].red == 200);
    CHECK(cells[1].green == 0);
}

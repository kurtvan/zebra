// Plain numbers about a picture, so an agent can ask "is this snapshot blank or black?" in one
// line of text instead of looking at it. Used by gv_image_stats (this folder) and its test.
#pragma once

#include <cstdint>
#include <string>
#include <vector>

namespace gv::tools {

/// Brightness numbers for a whole picture; brightness runs 0 (black) to 255 (white).
struct ImageStats
{
    int width{0};
    int height{0};
    double meanBrightness{0};
    double brightnessSpread{0}; //!< Standard deviation of brightness.
    double nearBlackShare{0};   //!< 0..1: pixels with brightness under 16.
};

/// One grid cell's mean colour, as 0..255 red, green and blue.
struct CellColour
{
    int red{0};
    int green{0};
    int blue{0};
};

/// Measures `rgb`, `width` x `height` pixels of 3 bytes each, top row first.
auto MeasureImage(const std::vector<std::uint8_t>& rgb, int width, int height) -> ImageStats;

/// Mean colour of each cell when the picture is cut into `columns` x `rows`, row by row.
auto MeasureGrid(const std::vector<std::uint8_t>& rgb, int width, int height, int columns, int rows)
    -> std::vector<CellColour>;

/// The one-line report: size, mean, spread and near-black share.
auto DescribeStats(const ImageStats& stats) -> std::string;

} // namespace gv::tools

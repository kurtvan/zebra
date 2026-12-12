// Picture measuring behind gv_image_stats: pure maths on RGB bytes, no image files, so it is
// unit tested with generated pictures.

#include "ImageStats.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gv::tools {

namespace {

constexpr double kNearBlackBelow = 16.0;

auto BrightnessAt(const std::vector<std::uint8_t>& rgb, std::size_t pixel) -> double
{
    const std::size_t at = pixel * 3;
    return 0.299 * rgb[at] + 0.587 * rgb[at + 1] + 0.114 * rgb[at + 2];
}

} // namespace

auto MeasureImage(const std::vector<std::uint8_t>& rgb, int width, int height) -> ImageStats
{
    ImageStats stats;
    stats.width = width;
    stats.height = height;

    const std::size_t count = static_cast<std::size_t>(width) * static_cast<std::size_t>(height);
    if (count == 0 || rgb.size() < count * 3)
        return stats;

    double sum = 0;
    double sumOfSquares = 0;
    std::size_t nearBlack = 0;
    for (std::size_t pixel = 0; pixel < count; ++pixel)
    {
        const double brightness = BrightnessAt(rgb, pixel);
        sum += brightness;
        sumOfSquares += brightness * brightness;
        nearBlack += brightness < kNearBlackBelow ? 1 : 0;
    }

    const double total = static_cast<double>(count);
    stats.meanBrightness = sum / total;
    stats.brightnessSpread = std::sqrt(std::max(0.0, sumOfSquares / total - stats.meanBrightness * stats.meanBrightness));
    stats.nearBlackShare = static_cast<double>(nearBlack) / total;
    return stats;
}

auto MeasureGrid(const std::vector<std::uint8_t>& rgb, int width, int height, int columns, int rows)
    -> std::vector<CellColour>
{
    std::vector<CellColour> cells;
    if (width <= 0 || height <= 0 || columns <= 0 || rows <= 0)
        return cells;

    for (int row = 0; row < rows; ++row)
    {
        for (int column = 0; column < columns; ++column)
        {
            const int left = column * width / columns;
            const int right = std::max(left + 1, (column + 1) * width / columns);
            const int top = row * height / rows;
            const int bottom = std::max(top + 1, (row + 1) * height / rows);

            double sums[3] = {0, 0, 0};
            for (int y = top; y < bottom; ++y)
                for (int x = left; x < right; ++x)
                    for (int channel = 0; channel < 3; ++channel)
                        sums[channel] += rgb[(static_cast<std::size_t>(y) * width + x) * 3 + channel];

            const double pixels = static_cast<double>((right - left) * (bottom - top));
            cells.push_back({static_cast<int>(std::lround(sums[0] / pixels)),
                             static_cast<int>(std::lround(sums[1] / pixels)),
                             static_cast<int>(std::lround(sums[2] / pixels))});
        }
    }
    return cells;
}

auto DescribeStats(const ImageStats& stats) -> std::string
{
    char line[160];
    std::snprintf(line, sizeof(line), "%dx%d  mean %.1f  spread %.1f  near-black %.1f%%", stats.width,
                  stats.height, stats.meanBrightness, stats.brightnessSpread, stats.nearBlackShare * 100.0);
    return line;
}

} // namespace gv::tools

// The fallback clip's size, bit rate and the sentence about it. See WebFallback.hpp.

#include "model/WebFallback.hpp"

#include <algorithm>
#include <cmath>

namespace gv::model {

namespace {

constexpr int kLongSide = 1280;
constexpr int kShortSide = 720;

/// `size` rounded down to an even number, at least 2: encoders want even sizes.
auto EvenSize(double size) -> int
{
    return std::max(2, static_cast<int>(size) & ~1);
}

} // namespace

auto ChooseFallbackClipSettings(int canvasWidth, int canvasHeight) -> FallbackClipSettings
{
    const double width = std::max(1, canvasWidth);
    const double height = std::max(1, canvasHeight);

    const bool standing = height > width;
    const double boxWidth = standing ? kShortSide : kLongSide;
    const double boxHeight = standing ? kLongSide : kShortSide;
    const double scale = std::min(boxWidth / width, boxHeight / height);

    FallbackClipSettings settings;
    settings.width = EvenSize(std::round(width * scale));
    settings.height = EvenSize(std::round(height * scale));

    const double pixelsPerSecond = double(settings.width) * settings.height * kFallbackClipFps;
    settings.bitRate = std::llround(pixelsPerSecond * kFallbackClipBitsPerPixel);
    return settings;
}

auto DescribeFallbackClip(const std::string& error) -> std::string
{
    if (error.empty())
        return std::string(kFallbackClipName) + " is ready for browsers that can't run the player.";

    return "There's no " + std::string(kFallbackClipName) +
           ", but the folder works without it: " + error;
}

} // namespace gv::model

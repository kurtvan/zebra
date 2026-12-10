#pragma once

// The render dialog's presets (Phone vertical, YouTube 1080p60, 4K): a size and a frame rate in one
// click. Picking one sets the show's canvas size, or is refused with a reason. Pure, no ImGui.

#include "model/Performance.hpp"

#include <algorithm>
#include <string>

namespace gv::app {

/// A video size and frame rate the render dialog offers in one click.
struct RenderPreset
{
    const char* name; //!< What the dialog's button says.
    int width;
    int height;
    int fps;
};

/// The render dialog's presets, in button order.
constexpr RenderPreset kRenderPresets[] = {
    {"Phone vertical", 1080, 1920, 30},
    {"YouTube 1080p60", 1920, 1080, 60},
    {"4K", 3840, 2160, 30},
};

/// The fixed canvas `preset` gives the show (Match screen off, as a video has one size).
inline auto CanvasForPreset(const RenderPreset& preset) -> model::Canvas
{
    return {.matchScreen = false, .width = preset.width, .height = preset.height};
}

/// Why `preset` can't be used, in plain words; empty when it can. `largestPicture` is the widest
/// or tallest picture this Mac's graphics can draw (0: not known, so nothing is refused).
inline auto RenderPresetRefusal(const RenderPreset& preset, int largestPicture) -> std::string
{
    const int longestSide = std::max(preset.width, preset.height);
    const bool tooBigForGraphics = largestPicture > 0 && longestSide > largestPicture;

    if (tooBigForGraphics)
    {
        return std::string(preset.name) + " needs pictures " + std::to_string(longestSide) +
               " pixels across, but this Mac's graphics can draw at most " +
               std::to_string(largestPicture) + ".";
    }

    const bool outsideCanvasLimits = longestSide > model::kMaxCanvasSize ||
                                     std::min(preset.width, preset.height) < model::kMinCanvasSize;
    if (outsideCanvasLimits)
        return std::string(preset.name) + " is a size the show's canvas can't take.";

    return {};
}

/// Whether the show renders as `preset` would: the same fixed canvas size and frame rate.
inline auto MatchesRenderPreset(const RenderPreset& preset, const model::Canvas& canvas, int fps)
    -> bool
{
    return canvas == CanvasForPreset(preset) && fps == preset.fps;
}

} // namespace gv::app

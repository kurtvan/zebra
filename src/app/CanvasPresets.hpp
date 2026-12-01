#pragma once

namespace gv::app {

/// A canvas size the Show panel offers in one click.
struct CanvasPreset
{
    int width;
    int height;
    const char* label; //!< What the size menu shows.
};

/// The canvas sizes the Show panel offers, in menu order.
constexpr CanvasPreset kCanvasPresets[] = {
    {1920, 1080, "1920 x 1080 (HD)"},
    {1280, 720, "1280 x 720"},
    {3840, 2160, "3840 x 2160 (4K)"},
    {3840, 1080, "3840 x 1080 (two HD screens side by side)"},
    {1080, 1920, "1080 x 1920 (vertical phone)"},
};

} // namespace gv::app

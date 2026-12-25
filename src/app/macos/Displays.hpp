#pragma once

// The displays plugged in now, from macOS. (SDL 2 only knows the ones there at launch.)

#include "app/OutputControl.hpp"

#include <cstdint>
#include <optional>
#include <vector>

struct SDL_Window;

namespace gv::app {

/// The displays plugged in now, the one with the menu bar first. A mirrored pair counts as one.
auto ListDisplays() -> std::vector<Display>;

/// True once after each display plugged in, unplugged or changed, and on the first call.
auto TakeDisplaysChanged() -> bool;

/// The Core Graphics id of the display `window` is on; none while it's on no display (hidden or
/// minimised).
auto DisplayOfWindow(SDL_Window* window) -> std::optional<std::uint32_t>;

} // namespace gv::app

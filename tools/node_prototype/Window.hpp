#pragma once

// The prototype's window, shown or hidden.

#include <SDL.h>

namespace gv::prototype {

inline constexpr int kWindowWidth = 1440;
inline constexpr int kWindowHeight = 900;

/// A window with OpenGL ready to draw in it, or null with the reason printed.
auto OpenWindow(bool isShown) -> SDL_Window*;

} // namespace gv::prototype

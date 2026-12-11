#pragma once

// Shows the editor window's finished frame without ever waiting forever for the screen. SDL's
// vsync waits for the display with no timeout, so it hangs while the display sleeps; Zebra turns
// it off (swap interval 0) and waits here instead: FramePacer decides, DisplayRefresh counts.

#include "app/FramePacer.hpp"

#include <chrono>
#include <memory>

struct SDL_Window;

namespace gv::app {

class DisplayRefresh;

/// Paces and swaps one window. Main thread only, with the window's GL context current.
class WindowSwap
{
public:
    /// `followDisplay` false (smoke runs) paces on a 60 fps timer and never waits on the display.
    WindowSwap(SDL_Window* window, bool followDisplay);
    ~WindowSwap();
    WindowSwap(const WindowSwap&) = delete;
    auto operator=(const WindowSwap&) -> WindowSwap& = delete;

    /// Waits until the next frame is due, then shows the window's back buffer.
    void WaitAndSwap();

private:
    void WaitForDisplay();
    void WaitForTimer();
    void WatchForDisplayRefreshes();
    void LogPacingChanges();
    auto SecondsNow() const -> double;

    SDL_Window* m_window;
    FramePacer m_pacer;
    std::unique_ptr<DisplayRefresh> m_display; //!< Null when the window never waits on it.
    std::chrono::steady_clock::time_point m_start{std::chrono::steady_clock::now()};
};

} // namespace gv::app

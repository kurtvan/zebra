#pragma once

// Shows the editor window's finished frame without ever waiting forever for the screen. SDL's
// vsync waits for the display with no timeout, so it hangs while the display sleeps; Zebra turns
// it off (swap interval 0) and waits here instead: FramePacer decides, DisplayRefresh counts.

#include "app/FramePacer.hpp"
#include "app/RefreshMisses.hpp"
#include "app/TickTiming.hpp"
#include "app/macos/DisplayRefresh.hpp"
#include "common/metrics/Metrics.hpp"

#include <chrono>
#include <cstdint>
#include <memory>
#include <optional>

struct SDL_Window;

namespace gv::app {

/// Paces and swaps one window. Main thread only, with the window's GL context current.
class WindowSwap
{
public:
    /// `followDisplay` false (smoke runs) paces on a 60 fps timer and never waits on the display.
    WindowSwap(SDL_Window* window, bool followDisplay);
    ~WindowSwap();
    WindowSwap(const WindowSwap&) = delete;
    auto operator=(const WindowSwap&) -> WindowSwap& = delete;

    /// Paces the window on the display with this Core Graphics id (the output window's) instead
    /// of the one it's on, so every frame the engine ticks is made for a refresh the audience
    /// sees. None: back to the window's own display.
    void PaceOnDisplay(std::optional<std::uint32_t> display)
    {
        m_paceOnDisplay = display;
    }

    /// Waits until the next frame is due, then shows the window's back buffer.
    void WaitAndSwap();

    /// When the frame just swapped reaches the screen, on the profiler's clock: the display
    /// link's output time for the refresh it swapped on, or the end of the swap on the timer.
    auto ShownAtNs() const -> std::uint64_t
    {
        return m_shownAtNs;
    }

    /// When the next frame is due to be swapped, on the profiler's clock: the display's next
    /// refresh, or the end of the next timer frame.
    auto NextFrameDueNs() const -> std::uint64_t;

    /// When the swap of the frame just swapped returned, on the profiler's clock.
    auto SwappedNs() const -> std::uint64_t
    {
        return m_swappedNs;
    }

private:
    void FollowPacingDisplay();
    void WaitForDisplay();
    void WaitForTimer();
    void WatchForDisplayRefreshes();
    void LogPacingChanges();
    void NoteSwapDelay();
    void SwapWindow();
    void CountMissedRefreshes();
    auto SecondsNow() const -> double;

    SDL_Window* m_window;
    FramePacer m_pacer;
    std::unique_ptr<DisplayRefresh> m_display; //!< Null when the window never waits on it.
    std::optional<std::uint32_t> m_paceOnDisplay; //!< None: the display the window is on.
    std::chrono::steady_clock::time_point m_start{std::chrono::steady_clock::now()};
    std::optional<Refresh> m_waitedFor;       //!< The refresh this frame woke on, if it waited.
    FrameRefreshes m_frame;                   //!< This frame's refresh counts.
    std::optional<FrameRefreshes> m_previous; //!< The last frame shown on a refresh.
    std::uint64_t m_shownAtNs{0};
    std::uint64_t m_swappedNs{0};
    RefreshClock m_refreshClock; //!< The display's refreshes as waited for, to predict the next.
    metrics::Latency m_swapDelay{"refresh to swap"}; //!< A refresh's tick to the swap.
};

} // namespace gv::app

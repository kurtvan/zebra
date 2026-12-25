#pragma once

// Shows the engine's finished frames in the output window, on a thread of its own: at every
// refresh of its display it shows the newest one. The editor never waits for it, however long
// the display takes, and it never waits for the editor.

#include "app/macos/DisplayRefresh.hpp"
#include "app/macos/OutputWindow.hpp"
#include "common/metrics/FrameClock.hpp"
#include "engine/FinishedFrames.hpp"

#include <atomic>
#include <chrono>
#include <cstdint>
#include <memory>
#include <thread>

namespace gv::app {

/// What paces the output.
enum class OutputPace
{
    Display, //!< The refreshes of the display it's on.
    Timer,   //!< 60 frames a second: smoke runs, whose display may be asleep.
};

/// Made, told to stop and destroyed on the main thread, with the editor's GL context current.
class OutputPresenter
{
public:
    OutputPresenter(std::unique_ptr<OutputWindow> window, std::uint32_t display, OutputPace pace);

    /// Waits for the thread to end: at once if HasStopped.
    ~OutputPresenter();
    OutputPresenter(const OutputPresenter&) = delete;
    auto operator=(const OutputPresenter&) -> OutputPresenter& = delete;

    /// Offers the engine's newest frame, for the display's next refresh.
    void Show(const engine::FinishedFrame& frame);

    /// Takes the window off the screen at once and tells the thread to end, without waiting.
    void Stop();

    /// True once its display was unplugged, even if it's back.
    auto LostDisplay() const -> bool
    {
        return m_window->LostDisplay();
    }

    auto HasStopped() const -> bool
    {
        return m_stopped;
    }

private:
    using Clock = std::chrono::steady_clock;

    void ShowFramesUntilStopped();
    auto WaitForRefresh() -> bool;
    auto WaitForDisplayRefresh() -> bool;
    void WaitForTimer();
    void ShowNewestFrame();
    void DrawLetterboxed(const engine::FinishedFrame& frame) const;
    void CountFrame(const engine::FinishedFrame& frame, double busyMs);
    void CountRefreshWithoutFrame();

    std::unique_ptr<OutputWindow> m_window;
    OutputPace m_pace;
    engine::FinishedFrames m_frames;
    std::atomic<bool> m_stop{false};
    std::atomic<bool> m_stopped{false};

    // The thread's own.
    std::uint32_t m_display;
    DisplayRefresh m_refreshes;
    metrics::FrameClock m_frameClock{"output"};
    Clock::time_point m_showsAt{};     //!< When a frame swapped now reaches the screen.
    Clock::time_point m_lastRefresh{}; //!< Or timer tick.
    long long m_lastTick{-1};          //!< The engine tick on screen; -1: nothing live.
    unsigned int m_readFbo{0};

    std::thread m_thread; //!< Last: it uses everything above.
};

} // namespace gv::app

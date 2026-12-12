// Shows the editor window's frame on the display's next refresh, or on a timer while the display
// has stalled or in smoke runs, so the frame loop never waits forever for the screen.

#include "app/WindowSwap.hpp"

#include "app/macos/DisplayRefresh.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"

#include <SDL.h>

#include <thread>

namespace gv::app {

namespace {

constexpr const char* kLogCategory = "app";

using Clock = std::chrono::steady_clock;

} // namespace

WindowSwap::WindowSwap(SDL_Window* window, bool followDisplay)
    : m_window(window)
    , m_pacer(followDisplay)
{
    // SDL's own vsync waits for the display with no timeout: WaitAndSwap waits instead.
    SDL_GL_SetSwapInterval(0);

    if (!followDisplay)
        return;

    m_display = std::make_unique<DisplayRefresh>();
}

WindowSwap::~WindowSwap() = default;

void WindowSwap::WaitAndSwap()
{
    const bool waitForDisplay = m_pacer.NextWait() == FrameWait::DisplayRefresh;

    if (waitForDisplay)
        WaitForDisplay();
    else
        WaitForTimer();

    LogPacingChanges();
    profiler::RunInZone("Present: swap", [this] { SDL_GL_SwapWindow(m_window); });
}

void WindowSwap::WaitForDisplay()
{
    GV_ZONE("Present: wait for display refresh");
    m_display->FollowDisplayOf(m_window);

    const bool refreshed = m_display->WaitForRefresh(m_pacer.Times().refreshTimeout);

    m_pacer.NoteRefreshWait(refreshed, SecondsNow());
}

void WindowSwap::WaitForTimer()
{
    GV_ZONE("Present: wait for frame timer");
    const double deadline = m_pacer.NextTimerDeadline(SecondsNow());
    const auto sinceStart = std::chrono::duration<double>(deadline);
    const auto wakeAt = m_start + std::chrono::duration_cast<Clock::duration>(sinceStart);

    std::this_thread::sleep_until(wakeAt);

    if (!m_display)
        return;

    WatchForDisplayRefreshes();
}

void WindowSwap::WatchForDisplayRefreshes()
{
    m_display->FollowDisplayOf(m_window);
    m_pacer.NoteTimerFrame(m_display->TakeRefreshed(), SecondsNow());

    const bool restartLink = m_pacer.TakeLinkRestart(SecondsNow());
    if (!restartLink)
        return;

    m_display->Restart();
}

void WindowSwap::LogPacingChanges()
{
    const bool firstStall = m_pacer.TakeFirstStall();
    const bool vsyncResumed = m_pacer.TakeVsyncResumed();

    if (firstStall)
        GV_LOG_WARN(kLogCategory,
                    "the display stopped refreshing (asleep, locked or off?): showing frames on a "
                    "timer until it refreshes again");

    if (vsyncResumed)
        GV_LOG_INFO(kLogCategory, "the display refreshes again: back to vsync");
}

auto WindowSwap::SecondsNow() const -> double
{
    return std::chrono::duration<double>(Clock::now() - m_start).count();
}

} // namespace gv::app

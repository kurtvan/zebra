// Shows the editor window's frame on the display's next refresh, or on a timer while the display
// has stalled or in smoke runs, so the frame loop never waits forever for the screen.

#include "app/WindowSwap.hpp"

#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/metrics/Metrics.hpp"

#include <SDL.h>

#include <algorithm>
#include <thread>
#include <utility>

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
    SwapWindow();
}

void WindowSwap::FollowPacingDisplay()
{
    if (m_paceOnDisplay)
        return m_display->FollowDisplay(*m_paceOnDisplay);

    m_display->FollowDisplayOf(m_window);
}

void WindowSwap::WaitForDisplay()
{
    GV_ZONE("Present: wait for display refresh");
    FollowPacingDisplay();
    m_frame.waitStarted = m_display->LatestRefresh().count;

    const FramePacingTimes& times = m_pacer.Times();
    m_waitedFor = m_display->WaitForRefresh(times.refreshTimeout, times.swapInTimeFor);

    if (m_waitedFor)
        m_refreshClock.NoteRefresh(m_waitedFor->count, m_waitedFor->arrivedNs);

    m_pacer.NoteRefreshWait(m_waitedFor.has_value(), SecondsNow());
}

auto WindowSwap::NextFrameDueNs() const -> std::uint64_t
{
    const std::uint64_t nowNs = profiler::NowNs();
    const bool waitsForDisplay = m_pacer.NextWait() == FrameWait::DisplayRefresh;

    if (waitsForDisplay)
        return m_refreshClock.NextAfter(nowNs);

    const double now = SecondsNow();
    const double untilDeadline = m_pacer.UpcomingTimerDeadline(now) - now;
    return nowNs + static_cast<std::uint64_t>(untilDeadline * 1e9);
}

/// How far past the refresh's tick the frame is swapped: near 0 when it waited for the tick,
/// more when it was finished late and shown on a refresh that had already ticked.
void WindowSwap::NoteSwapDelay()
{
    if (!m_waitedFor)
        return;

    const std::uint64_t nowNs = profiler::NowNs();
    const std::uint64_t delayNs =
        nowNs > m_waitedFor->arrivedNs ? nowNs - m_waitedFor->arrivedNs : 0;

    m_swapDelay.Add(static_cast<double>(delayNs) / 1e6);
}

void WindowSwap::WaitForTimer()
{
    GV_ZONE("Present: wait for frame timer");
    m_waitedFor.reset();
    m_previous.reset();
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
    FollowPacingDisplay();
    m_pacer.NoteTimerFrame(m_display->TakeRefreshed(), SecondsNow());

    const bool restartLink = m_pacer.TakeLinkRestart(SecondsNow());
    if (!restartLink)
        return;

    m_display->Restart();
}

/// Shows the frame, and notes when it reaches the screen and whether it missed a refresh.
void WindowSwap::SwapWindow()
{
    NoteSwapDelay();
    profiler::RunInZone("Present: swap", [this] { SDL_GL_SwapWindow(m_window); });
    m_swappedNs = profiler::NowNs();
    m_shownAtNs = m_swappedNs;

    if (!m_waitedFor)
        return;

    m_shownAtNs = std::max(m_shownAtNs, m_waitedFor->showsAtNs);
    m_frame.shownOn = m_waitedFor->count;
    m_frame.swapEnded = m_display->LatestRefresh().count;
    CountMissedRefreshes();
}

/// Reports refreshes that passed since the last frame with nothing new to show, by cause.
void WindowSwap::CountMissedRefreshes()
{
    const auto previous = std::exchange(m_previous, m_frame);

    if (!previous)
        return;

    const MissedRefreshes missed = gv::app::CountMissedRefreshes(*previous, m_frame);

    metrics::CountEvent(metrics::Event::RefreshMissedBusy, missed.busy);
    metrics::CountEvent(metrics::Event::RefreshMissedSwap, missed.swapBlocked);
    metrics::CountEvent(metrics::Event::RefreshMissedWake, missed.wokeLate);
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

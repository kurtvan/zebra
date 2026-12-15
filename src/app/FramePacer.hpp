#pragma once

// When the editor window shows its next frame: on the display's next refresh (vsync), or on a
// 60 fps timer when nothing may wait on the display (smoke runs) or the display has stopped
// refreshing (asleep, locked, off). Pure decisions with the time passed in; WindowSwap waits.

#include <algorithm>

namespace gv::app {

/// What the next frame waits for before it's shown.
enum class FrameWait
{
    DisplayRefresh, //!< The display's next refresh, for at most `refreshTimeout`.
    Timer,          //!< The next tick of a 60 fps timer.
};

/// How the pacer waits and gives up, in seconds.
struct FramePacingTimes {
    double timerFrame{1.0 / 60.0}; //!< One frame on the timer.
    double refreshTimeout{0.2};    //!< A refresh later than this means the display has stalled.
    double steadyBeforeVsync{0.5}; //!< How long refreshes must keep coming before vsync returns.
    double restartLinkEvery{2.0};  //!< While stalled, how often to start the display link afresh.
    /// How long after a refresh's tick a frame swapped then still reaches the screen with it. The
    /// display link ticks about 7 ms before the screen refreshes, and the window server takes a
    /// frame until a few ms before that.
    double swapInTimeFor{0.003};
};

/// Whether a frame finished after a refresh ticked should be shown on that refresh rather than
/// wait for the next. Yes if no frame was shown on it and it ticked `sinceRefresh` seconds ago,
/// within `inTimeFor`: a frame later than that reaches the screen with the next refresh anyway,
/// so it waits for it and is drawn fresh, rather than racing the next frame to the screen.
inline auto ShowOnPassedRefresh(bool refreshUnused, double sinceRefresh, double inTimeFor) -> bool
{
    return refreshUnused && sinceRefresh <= inTimeFor;
}

/// Chooses each frame's wait, falls back to the timer when the display stalls, and goes back to
/// vsync once the display refreshes steadily again.
class FramePacer
{
public:
    /// `followDisplay` false puts every frame on the timer: nothing ever waits on the display.
    explicit FramePacer(bool followDisplay, FramePacingTimes times = {})
        : m_times(times)
        , m_followDisplay(followDisplay)
        , m_wait(followDisplay ? FrameWait::DisplayRefresh : FrameWait::Timer)
    {
    }

    auto NextWait() const -> FrameWait
    {
        return m_wait;
    }

    auto Times() const -> const FramePacingTimes&
    {
        return m_times;
    }

    /// After waiting for the display at `now`: whether it refreshed in time. If it didn't, the
    /// display has stalled and frames go on the timer from now on.
    void NoteRefreshWait(bool refreshed, double now)
    {
        if (refreshed)
            return;

        m_wait = FrameWait::Timer;
        m_timerDeadline = now;
        m_refreshingSince = kNever;
        m_lastLinkRestart = now;
        m_stallToReport = !m_stalledBefore;
        m_stalledBefore = true;
    }

    /// When the timer frame that starts at `now` should end. A late frame doesn't make the next
    /// ones hurry to catch up.
    auto NextTimerDeadline(double now) -> double
    {
        m_timerDeadline += m_times.timerFrame;

        const bool runningLate = m_timerDeadline < now;
        if (runningLate)
            m_timerDeadline = now;

        return m_timerDeadline;
    }

    /// When the next timer frame, starting at `now`, will end. Doesn't move the timer on.
    auto UpcomingTimerDeadline(double now) const -> double
    {
        return std::max(m_timerDeadline + m_times.timerFrame, now);
    }

    /// After a timer frame at `now`: whether the display refreshed since the last one. Refreshes
    /// that keep coming for `steadyBeforeVsync`, with no gap over `refreshTimeout`, bring vsync
    /// back.
    void NoteTimerFrame(bool displayRefreshed, double now)
    {
        if (!m_followDisplay)
            return;

        ForgetRefreshesAfterGap(now);

        if (!displayRefreshed)
            return;

        NoteRefreshSeen(now);

        const bool refreshesAreSteady = now - m_refreshingSince >= m_times.steadyBeforeVsync;
        if (!refreshesAreSteady)
            return;

        m_wait = FrameWait::DisplayRefresh;
        m_vsyncResumed = true;
    }

    /// True when the display link should be started afresh: a link made while the display slept
    /// may never tick again. At most every `restartLinkEvery`, while stalled with no refreshes.
    auto TakeLinkRestart(double now) -> bool
    {
        const bool stalled = m_followDisplay && m_wait == FrameWait::Timer;
        const bool refreshesComing = m_refreshingSince != kNever;
        const bool restartDue = now - m_lastLinkRestart >= m_times.restartLinkEvery;

        if (!stalled || refreshesComing || !restartDue)
            return false;

        m_lastLinkRestart = now;
        return true;
    }

    /// True once, after the first stall ever, so the warning is logged only once.
    auto TakeFirstStall() -> bool
    {
        const bool report = m_stallToReport;
        m_stallToReport = false;
        return report;
    }

    /// True once after each return to vsync.
    auto TakeVsyncResumed() -> bool
    {
        const bool resumed = m_vsyncResumed;
        m_vsyncResumed = false;
        return resumed;
    }

private:
    static constexpr double kNever = -1.0;

    void NoteRefreshSeen(double now)
    {
        m_lastRefreshSeen = now;

        if (m_refreshingSince == kNever)
            m_refreshingSince = now;
    }

    /// A gap longer than the timeout means refreshes stopped again: steadiness starts over.
    void ForgetRefreshesAfterGap(double now)
    {
        const bool gapTooLong = now - m_lastRefreshSeen > m_times.refreshTimeout;
        if (!gapTooLong)
            return;

        m_refreshingSince = kNever;
    }

    FramePacingTimes m_times;
    bool m_followDisplay;
    FrameWait m_wait;
    double m_timerDeadline{0.0};      //!< When the current timer frame ends.
    double m_refreshingSince{kNever}; //!< When refreshes started coming again while stalled.
    double m_lastRefreshSeen{kNever}; //!< The last timer frame that saw a refresh.
    double m_lastLinkRestart{0.0};
    bool m_stalledBefore{false};
    bool m_stallToReport{false};
    bool m_vsyncResumed{false};
};

} // namespace gv::app

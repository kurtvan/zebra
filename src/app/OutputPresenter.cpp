// The output window's thread: wait for its display's refresh, take the newest finished frame,
// draw it letterboxed, swap.

#include "app/OutputPresenter.hpp"

#include "common/FitRect.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "common/metrics/Metrics.hpp"

#include <algorithm>
#include <optional>
#include <utility>

#include <pthread.h>

namespace gv::app {

namespace {

constexpr const char* kLogCategory = "output";

/// A refresh later than this means the display is asleep or gone. Short, so that closing the
/// window never takes longer.
constexpr double kRefreshTimeoutSeconds = 0.1;

/// While no refresh comes, how often to start the display link afresh: one made while the
/// display slept may never tick again.
constexpr std::chrono::seconds kRestartLinkEvery{2};

/// How long after a refresh a frame can still arrive and be shown on it (see FramePacingTimes).
constexpr std::chrono::milliseconds kLateFramePatience{3};

constexpr std::chrono::microseconds kTimerFrame{16667};

} // namespace

OutputPresenter::OutputPresenter(std::unique_ptr<OutputWindow> window,
                                 std::uint32_t display,
                                 OutputPace pace)
    : m_window(std::move(window))
    , m_pace(pace)
    , m_display(display)
    , m_thread([this] { ShowFramesUntilStopped(); })
{
}

OutputPresenter::~OutputPresenter()
{
    Stop();
    m_thread.join();
    m_frames.DeleteTextures();
}

void OutputPresenter::Show(const engine::FinishedFrame& frame)
{
    m_frames.Publish(frame);
}

void OutputPresenter::Stop()
{
    m_window->Hide();
    m_stop = true;
}

void OutputPresenter::ShowFramesUntilStopped()
{
    profiler::NameThisThread("Output");
    pthread_set_qos_class_self_np(QOS_CLASS_USER_INTERACTIVE, 0); // what the audience sees
    m_window->MakeContextCurrent();
    gl::GenFramebuffers(1, &m_readFbo);
    m_lastRefresh = Clock::now();

    while (!m_stop)
    {
        const bool refreshed = WaitForRefresh();

        if (refreshed)
            ShowNewestFrame();
    }

    gl::DeleteFramebuffers(1, &m_readFbo);
    m_window->ReleaseContext();
    m_stopped = true;
}

/// Waits for the moment to show the next frame. False if the display didn't refresh.
auto OutputPresenter::WaitForRefresh() -> bool
{
    if (m_pace == OutputPace::Display)
        return WaitForDisplayRefresh();

    WaitForTimer();
    return true;
}

auto OutputPresenter::WaitForDisplayRefresh() -> bool
{
    GV_ZONE("Output: wait for display refresh");
    m_refreshes.FollowDisplay(m_display);
    const auto refresh = m_refreshes.WaitForRefresh(kRefreshTimeoutSeconds, 0.0);

    if (refresh)
    {
        m_lastRefresh = Clock::now();
        m_showsAt = Clock::time_point(std::chrono::nanoseconds(refresh->showsAtNs));
        return true;
    }

    m_frameClock.Pause(); // the display is asleep: not one long frame

    const bool restartDue = Clock::now() - m_lastRefresh >= kRestartLinkEvery;
    if (restartDue)
    {
        m_lastRefresh = Clock::now();
        m_refreshes.Restart();
    }

    return false;
}

void OutputPresenter::WaitForTimer()
{
    m_lastRefresh = std::max(m_lastRefresh + kTimerFrame, Clock::now());
    std::this_thread::sleep_until(m_lastRefresh);
    m_showsAt = m_lastRefresh;
}

void OutputPresenter::ShowNewestFrame()
{
    GV_ZONE("Output: show the newest frame");
    const auto frame = m_frames.Take(kLateFramePatience);

    if (!frame)
        return CountRefreshWithoutFrame();

    const auto started = Clock::now();
    DrawLetterboxed(*frame);
    m_frames.FenceTaken();
    m_window->Swap();

    const std::chrono::duration<double, std::milli> busy = Clock::now() - started;
    CountFrame(*frame, busy.count());
}

void OutputPresenter::DrawLetterboxed(const engine::FinishedFrame& frame) const
{
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);

    const Rect fit =
        FitRect(frame.width, frame.height, m_window->WidthInPixels(), m_window->HeightInPixels());

    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture,
                           0);
    glBlitFramebuffer(0, 0, frame.width, frame.height, fit.x, fit.y, fit.x + fit.width,
                      fit.y + fit.height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
}

/// Only new pictures count as frames, so a repeated one shows as a long frame, as it looks.
void OutputPresenter::CountFrame(const engine::FinishedFrame& frame, double busyMs)
{
    const long long previousTick = std::exchange(m_lastTick, frame.tick);
    const bool nothingLive = frame.tick < 0 || previousTick < 0;

    if (nothingLive)
        return m_frameClock.Pause();

    const long long ticksOn = frame.tick - previousTick;

    if (ticksOn == 0)
        return metrics::CountEvent(metrics::Event::OutputFrameRepeated);

    m_frameClock.EndFrameShownAt(busyMs, m_showsAt);

    if (ticksOn > 1)
        metrics::CountEvent(metrics::Event::OutputFrameSkipped, static_cast<int>(ticksOn - 1));
}

void OutputPresenter::CountRefreshWithoutFrame()
{
    if (m_lastTick >= 0)
        metrics::CountEvent(metrics::Event::OutputFrameRepeated);
}

} // namespace gv::app

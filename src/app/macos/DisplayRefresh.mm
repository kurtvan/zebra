// The refreshes of the display a window is on, from a Core Video display link (the same clock
// SDL's own vsync waits on, but every wait here has a timeout). Used by WindowSwap.

#include "app/macos/DisplayRefresh.hpp"

#include "app/FramePacer.hpp"

#include "common/Profiler.hpp"

#include <SDL.h>
#include <SDL_syswm.h>

#import <AppKit/AppKit.h>
#import <CoreVideo/CoreVideo.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mach/mach_time.h>
#include <mutex>

// CVDisplayLink is deprecated from macOS 15 in favour of NSView's display link, but still works
// and is what SDL2 itself uses.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace gv::app {

struct DisplayRefresh::Link {
    std::mutex mutex;
    std::condition_variable refreshed;
    Refresh latest;                  //!< The newest refresh (guarded by `mutex`).
    std::uint64_t refreshesSeen{0};  //!< `latest.count` when the waiting thread last looked.
    profiler::Track* track{nullptr}; //!< Core Video's thread's refreshes in a trace.
    CVDisplayLinkRef displayLink{nullptr};
    CGDirectDisplayID display{0};
};

namespace {

/// How long a refresh shows in a trace: a tick mark, not a span.
constexpr std::uint64_t kRefreshMarkNs = 200'000;

/// Nanoseconds from now until `hostTime` (mach_absolute_time units), 0 if it has passed.
auto NanosecondsUntil(std::uint64_t hostTime) -> std::uint64_t
{
    static const mach_timebase_info_data_t timebase = [] {
        mach_timebase_info_data_t info{};
        mach_timebase_info(&info);
        return info;
    }();

    const std::uint64_t now = mach_absolute_time();

    if (hostTime <= now)
        return 0;

    return (hostTime - now) * timebase.numer / timebase.denom;
}

/// Puts the refresh in a trace, while one records. Never allocates: the track exists already.
void MarkRefreshInTrace(const DisplayRefresh::Link& link, std::uint64_t arrivedNs)
{
    const bool recording = profiler::IsRecording();

    if (!recording)
        return;

    profiler::RecordZone(link.track,
                         {"Display: refresh", nullptr, arrivedNs, arrivedNs + kRefreshMarkNs});
}

/// Called on Core Video's thread at every refresh of the display.
auto CountRefresh(CVDisplayLinkRef,
                  const CVTimeStamp*,
                  const CVTimeStamp* outputTime,
                  CVOptionFlags,
                  CVOptionFlags*,
                  void* context) -> CVReturn
{
    auto* link = static_cast<DisplayRefresh::Link*>(context);
    const std::uint64_t arrivedNs = profiler::NowNs();
    const std::uint64_t showsAtNs = arrivedNs + NanosecondsUntil(outputTime->hostTime);

    {
        std::lock_guard lock(link->mutex);
        link->latest = {link->latest.count + 1, arrivedNs, showsAtNs};
    }

    link->refreshed.notify_all();
    MarkRefreshInTrace(*link, arrivedNs);
    return kCVReturnSuccess;
}

/// The display `window` is on, or the main display if it isn't on any (hidden, or unknown).
auto DisplayOfWindow(SDL_Window* window) -> CGDirectDisplayID
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    const bool isCocoaWindow =
        SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_COCOA;

    if (!isCocoaWindow)
        return CGMainDisplayID();

    NSScreen* screen = info.info.cocoa.window.screen;
    NSNumber* screenNumber = screen.deviceDescription[@"NSScreenNumber"];

    if (screenNumber == nil)
        return CGMainDisplayID();

    return screenNumber.unsignedIntValue;
}

void StartDisplayLink(DisplayRefresh::Link& link)
{
    CVDisplayLinkCreateWithCGDisplay(link.display, &link.displayLink);

    if (link.displayLink == nullptr)
        return;

    CVDisplayLinkSetOutputCallback(link.displayLink, &CountRefresh, &link);
    CVDisplayLinkStart(link.displayLink);
}

void StopDisplayLink(DisplayRefresh::Link& link)
{
    if (link.displayLink == nullptr)
        return;

    CVDisplayLinkStop(link.displayLink);
    CVDisplayLinkRelease(link.displayLink);
    link.displayLink = nullptr;
}

} // namespace

DisplayRefresh::DisplayRefresh()
    : m_link(std::make_unique<Link>())
{
    constexpr size_t kRefreshesKept = 4096;
    m_link->track =
        profiler::MakeTrack("Display refreshes", profiler::TrackKind::Thread, kRefreshesKept);
}

DisplayRefresh::~DisplayRefresh()
{
    StopDisplayLink(*m_link);
}

void DisplayRefresh::FollowDisplayOf(SDL_Window* window)
{
    FollowDisplay(DisplayOfWindow(window));
}

void DisplayRefresh::FollowDisplay(std::uint32_t display)
{
    const bool alreadyFollowing = display == m_link->display && m_link->displayLink != nullptr;

    if (alreadyFollowing)
        return;

    m_link->display = display;
    Restart();
}

void DisplayRefresh::Restart()
{
    StopDisplayLink(*m_link);
    StartDisplayLink(*m_link);
}

auto DisplayRefresh::WaitForRefresh(double timeoutSeconds, double inTimeForSeconds)
    -> std::optional<Refresh>
{
    std::unique_lock lock(m_link->mutex);
    const Refresh passed = m_link->latest;
    const bool passedUnused = passed.count != m_link->refreshesSeen;
    const double sincePassed = static_cast<double>(profiler::NowNs() - passed.arrivedNs) / 1e9;

    if (ShowOnPassedRefresh(passedUnused, sincePassed, inTimeForSeconds))
    {
        m_link->refreshesSeen = passed.count;
        return passed;
    }

    const auto timeout = std::chrono::duration<double>(timeoutSeconds);
    const bool refreshed = m_link->refreshed.wait_for(
        lock, timeout, [&] { return m_link->latest.count != passed.count; });

    m_link->refreshesSeen = m_link->latest.count;

    if (!refreshed)
        return std::nullopt;

    return m_link->latest;
}

auto DisplayRefresh::LatestRefresh() const -> Refresh
{
    std::lock_guard lock(m_link->mutex);
    return m_link->latest;
}

auto DisplayRefresh::TakeRefreshed() -> bool
{
    std::lock_guard lock(m_link->mutex);
    const bool refreshed = m_link->latest.count != m_link->refreshesSeen;

    m_link->refreshesSeen = m_link->latest.count;
    return refreshed;
}

} // namespace gv::app

// The refreshes of the display a window is on, from a Core Video display link (the same clock
// SDL's own vsync waits on, but every wait here has a timeout). Used by WindowSwap.

#include "app/macos/DisplayRefresh.hpp"

#include <SDL.h>
#include <SDL_syswm.h>

#import <AppKit/AppKit.h>
#import <CoreVideo/CoreVideo.h>

#include <chrono>
#include <condition_variable>
#include <cstdint>
#include <mutex>

// CVDisplayLink is deprecated from macOS 15 in favour of NSView's display link, but still works
// and is what SDL2 itself uses.
#pragma clang diagnostic ignored "-Wdeprecated-declarations"

namespace gv::app {

struct DisplayRefresh::Link {
    std::mutex mutex;
    std::condition_variable refreshed;
    std::uint64_t refreshCount{0};  //!< Refreshes since the link started (guarded by `mutex`).
    std::uint64_t refreshesSeen{0}; //!< `refreshCount` when the main thread last looked.
    CVDisplayLinkRef displayLink{nullptr};
    CGDirectDisplayID display{0};
};

namespace {

/// Called on Core Video's thread at every refresh of the display.
auto CountRefresh(CVDisplayLinkRef,
                  const CVTimeStamp*,
                  const CVTimeStamp*,
                  CVOptionFlags,
                  CVOptionFlags*,
                  void* context) -> CVReturn
{
    auto* link = static_cast<DisplayRefresh::Link*>(context);

    {
        std::lock_guard lock(link->mutex);
        ++link->refreshCount;
    }

    link->refreshed.notify_all();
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
}

DisplayRefresh::~DisplayRefresh()
{
    StopDisplayLink(*m_link);
}

void DisplayRefresh::FollowDisplayOf(SDL_Window* window)
{
    const CGDirectDisplayID display = DisplayOfWindow(window);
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

auto DisplayRefresh::WaitForRefresh(double timeoutSeconds) -> bool
{
    std::unique_lock lock(m_link->mutex);
    const std::uint64_t countBefore = m_link->refreshCount;
    const auto timeout = std::chrono::duration<double>(timeoutSeconds);

    const bool refreshed = m_link->refreshed.wait_for(
        lock, timeout, [&] { return m_link->refreshCount != countBefore; });

    m_link->refreshesSeen = m_link->refreshCount;
    return refreshed;
}

auto DisplayRefresh::TakeRefreshed() -> bool
{
    std::lock_guard lock(m_link->mutex);
    const bool refreshed = m_link->refreshCount != m_link->refreshesSeen;

    m_link->refreshesSeen = m_link->refreshCount;
    return refreshed;
}

} // namespace gv::app

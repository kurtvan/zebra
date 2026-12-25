// Listing displays through AppKit's screens, and Core Graphics for the identity that survives
// unplugging.

#include "app/macos/Displays.hpp"

#include <SDL.h>
#include <SDL_syswm.h>

#import <AppKit/AppKit.h>

#include <atomic>

namespace gv::app {

namespace {

auto DisplayIdOf(NSScreen* screen) -> std::uint32_t
{
    NSNumber* number = screen.deviceDescription[@"NSScreenNumber"];
    return number.unsignedIntValue;
}

auto UuidOf(std::uint32_t display) -> std::string
{
    const CFUUIDRef uuid = CGDisplayCreateUUIDFromDisplayID(display);
    if (uuid == nullptr)
        return {};

    NSString* text = CFBridgingRelease(CFUUIDCreateString(nullptr, uuid));
    CFRelease(uuid);
    return text.UTF8String;
}

auto DescribeScreen(NSScreen* screen) -> Display
{
    const NSSize pixels = [screen convertRectToBacking:screen.frame].size;

    Display display;
    display.id = DisplayIdOf(screen);
    display.uuid = UuidOf(display.id);
    display.name = screen.localizedName.UTF8String;
    display.width = static_cast<int>(pixels.width);
    display.height = static_cast<int>(pixels.height);
    display.x = static_cast<int>(screen.frame.origin.x);
    display.y = static_cast<int>(screen.frame.origin.y);
    display.pixelsPerPoint = screen.backingScaleFactor;
    return display;
}

} // namespace

auto ListDisplays() -> std::vector<Display>
{
    std::vector<Display> displays;

    for (NSScreen* screen in NSScreen.screens)
        displays.push_back(DescribeScreen(screen));

    return displays;
}

auto TakeDisplaysChanged() -> bool
{
    static std::atomic<bool> changed{true};
    static const id observer = [NSNotificationCenter.defaultCenter
        addObserverForName:NSApplicationDidChangeScreenParametersNotification
                    object:nil
                     queue:nil
                usingBlock:^(NSNotification*) { changed = true; }];
    (void) observer;

    return changed.exchange(false);
}

auto DisplayOfWindow(SDL_Window* window) -> std::optional<std::uint32_t>
{
    SDL_SysWMinfo info;
    SDL_VERSION(&info.version);
    const bool isCocoaWindow =
        SDL_GetWindowWMInfo(window, &info) && info.subsystem == SDL_SYSWM_COCOA;

    if (!isCocoaWindow)
        return std::nullopt;

    NSScreen* screen = info.info.cocoa.window.screen;
    if (screen == nil)
        return std::nullopt;

    return DisplayIdOf(screen);
}

} // namespace gv::app

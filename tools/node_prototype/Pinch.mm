// Listens to macOS for magnify events. See Pinch.hpp.

#include "Pinch.hpp"

#import <AppKit/AppKit.h>

#include <algorithm>

namespace gv::prototype {

namespace {
double g_pinch = 1.0; //!< Since the last TakePinch (main thread only).
} // namespace

void ListenForPinches()
{
    [NSEvent addLocalMonitorForEventsMatchingMask:NSEventMaskMagnify
                                          handler:^NSEvent*(NSEvent* event) {
                                            g_pinch *= std::max(1.0 + event.magnification, 0.1);
                                            return event;
                                          }];
}

auto TakePinch() -> float
{
    const double pinch = g_pinch;
    g_pinch = 1.0;
    return static_cast<float>(pinch);
}

} // namespace gv::prototype

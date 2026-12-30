#pragma once

// What SDL doesn't tell about the trackpad: pinches, and when a scroll is only macOS gliding on.

namespace gv::prototype {

/// Starts listening, and stops the scrolling macOS adds once the fingers have left the trackpad.
/// Call once, after the window is made.
void ListenToTrackpad();
/// The pinch since the last time it was asked, as a zoom factor (1: none).
auto TakePinch() -> float;

} // namespace gv::prototype

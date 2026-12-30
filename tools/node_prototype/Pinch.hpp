#pragma once

// Trackpad pinches, which SDL doesn't pass on.

namespace gv::prototype {

/// Starts listening. Call once, after the window is made.
void ListenForPinches();
/// The pinch since the last time it was asked, as a zoom factor (1: none).
auto TakePinch() -> float;

} // namespace gv::prototype

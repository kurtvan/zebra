#pragma once

// The Threshold node's rule, shared by the node and its tests: a number in, on/off (1 or 0) out.

namespace gv::model {

/// Whether a Threshold is on this frame, given whether it was on last frame: it turns on once `input` is above
/// `level` and off again once it falls below level - `hysteresis`. In between it stays as it was, so a noisy
/// signal near the level doesn't flicker.
auto ThresholdOn(bool wasOn, float input, float level, float hysteresis) -> bool;

} // namespace gv::model

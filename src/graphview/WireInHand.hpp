#pragma once

// A wire being dragged by one end: which pin it's still in, where the other end is, and what
// letting go does. Pure.

#include "graphview/Seen.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

/// How far from a pin's middle a press still takes it, in points.
inline constexpr float kPinReach = 14.0f;

struct WireInHand {
    int level{0};
    Pin fixed{};               //!< The end that stays.
    int lifted{-1};            //!< Level::wires: the one unplugged to drag it. -1: a new one.
    Vec3 loose{};              //!< The other end, on the wires' plane.
    std::optional<Pin> over{}; //!< The pin the hand is on.
    std::vector<bool> loops{}; //!< By node: whether wiring it to `fixed` would make it feed itself.
};

/// Starts a wire at `pin`, or if that's an input with one in, unplugs that wire's end from it.
auto TakeWire(const Level& level, int levelPlace, const Pin& pin) -> WireInHand;

/// Whether letting go on `pin` connects the wire: an input and an output of the same kind, and no
/// loop.
auto Accepts(const Level& level, const WireInHand& wire, const Pin& pin) -> bool;

/// Lets go: connects it, unplugs it if it's over nothing, or puts it back if it's over a pin that
/// won't have it. `history` keeps the wires as they were if that changes them.
void DropWire(Graph& graph, const WireInHand& wire, WiringHistory& history);

} // namespace gv::graphview

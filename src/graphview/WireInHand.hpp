#pragma once

// A wire being dragged by one end: which pin it's still in, where the other end is, and what
// letting go asks for. Pure.

#include "graphview/Seen.hpp"
#include "graphview/Wishes.hpp"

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
    std::vector<Pin> takers{}; //!< Those it can go in, as whoever has the graph says.
};

/// A wire that stands out, with some pins: it's picked, or a node would go there if it were let go.
struct LitWire {
    int level{0};
    int wire{0}; //!< Level::wires.
    std::vector<Pin> pins{};
    Vec3 colour{};
};

/// Starts a wire at `pin`, or if that's an input with one in, unplugs that wire's end from it.
auto TakeWire(const Level& level, int levelPlace, const Pin& pin) -> WireInHand;

/// What a wish calls a pin.
auto NameOf(const Graph& graph, int level, const Pin& pin) -> PinName;

struct PinOnLevel {
    int level{0};
    Pin pin{};
};

/// The pin with this name. Nullopt: it isn't there, or not shown, as on a collapsed node.
auto PinNamed(const Graph& graph, const PinName& name) -> std::optional<PinOnLevel>;

/// What letting go on `pin` asks for, or over nothing. Nullopt: nothing, as on the pin it's from.
auto WishFor(const Graph& graph, const WireInHand& wire, const std::optional<Pin>& pin)
    -> std::optional<Wish>;

/// The same wire in `now`, another frame's graph, with no takers yet. Nullopt: its pin has gone, or
/// the wire that was picked up.
auto FindAgain(const Graph& was, const WireInHand& wire, const Graph& now)
    -> std::optional<WireInHand>;

} // namespace gv::graphview

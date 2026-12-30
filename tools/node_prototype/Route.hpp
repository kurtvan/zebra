#pragma once

// The way square wires take: along, up or down, and along again, round nodes and clear of each
// other. Pure.

#include "Graph.hpp"

#include <vector>

namespace gv::prototype {

/// A pin's middle in its node's own units, where its wire ends: at the edge of the side in view.
/// One from the far side isn't seen, and its wire comes out from behind that edge. `isInput`: it's
/// on the left side. `isSquare`: in the square styles pins are at the front edge.
auto PinPlace(const Node& node, Vec3 pin, bool isInput, bool isSquare) -> Vec3;

/// A wire to route, in its level's own units.
struct WireEnds {
    Vec3 start{}, end{};
    float leaves{0.0f},
        arrives{0.0f};    //!< How far across it must be clear of the two nodes it joins.
    int from{-1}, to{-1}; //!< Those nodes: places in the list of nodes.

    auto operator==(const WireEnds&) const -> bool = default;
};

auto EndsOf(const Level& level, const Wire& wire, bool isSquare) -> WireEnds;
/// What a node covers on its level, seen from the front.
auto CoverOf(const Node& node) -> Rect;

/// A wire's corners, from its start (leaving to the right) to its end (arriving from the left).
using Way = std::vector<Vec3>;

/// A way for each wire. One that can't avoid every node, or every other wire, takes the
/// straightest.
auto RouteWires(const std::vector<WireEnds>& wires, const std::vector<Rect>& nodes)
    -> std::vector<Way>;

/// The place a share (0..1) of the way along.
auto PlaceAlong(const Way& way, float share) -> Vec3;

} // namespace gv::prototype

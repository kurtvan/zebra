#pragma once

// The ways a level's wires take, for drawing them and for finding the one under something: a node
// that's carried over them, or the pointer. Pure.

#include "graphview/Route.hpp"

#include <vector>

namespace gv::graphview {

/// Kept until something on the level moves.
struct WireRoutes {
    std::vector<WireEnds> wires{};
    std::vector<Rect> nodes{}; //!< What each covers.
    std::vector<int> carried{}; //!< The nodes that are carried over the wires.
    std::vector<Way> ways{};   //!< Of Level::wires, one each.
};

/// Brings `routes` up to date with the level as it's seen now.
void RouteLevel(const SeenLevel& seen, WireRoutes& routes);

/// RouteWires, but the wires run as if the nodes `carried` weren't there, so they stay put under
/// them. Those nodes' own still go round them.
auto RouteUnder(const std::vector<WireEnds>& wires,
                const std::vector<Rect>& nodes,
                const std::vector<int>& carried) -> std::vector<Way>;

/// The wires that run through `box`, the nearest to its middle first: places in Level::wires.
auto WiresThrough(const WireRoutes& routes, const Rect& box) -> std::vector<int>;

} // namespace gv::graphview

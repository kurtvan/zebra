#pragma once

// The box that's dragged over empty ground, and which nodes and wires it takes. It's kept on the
// level, not the window, so it stays round what it's round when the view moves. Pure.

#include "graphview/Picks.hpp"
#include "graphview/WireRoutes.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

struct BoxInHand {
    int level{0};
    Vec3 from{}, to{};      //!< Two corners, on the plane the level's wires run in.
    bool isAdding{false};   //!< To what's picked already.
    bool isForWires{false}; //!< Not for nodes, even if it touches some.
    Picks taken{};          //!< What's picked if it's let go now.
};

auto RectOf(const BoxInHand& box) -> Rect;

/// The nodes that `onLevel` touches, as they're seen: a turned one is narrower. Never those at a
/// group's edge.
auto NodesTouched(const SeenLevel& seen, const Rect& onLevel) -> std::vector<int>;

/// The nodes that `box` touches, or if there are none, the wires, added to `picked` if it says so.
/// Nodes that are picked already aren't given up for wires, unless it's a box for those.
auto TakenBy(const BoxInHand& box,
             const Graph& graph,
             const SeenLevel& seen,
             const WireRoutes& routes,
             const Picks& picked) -> Picks;

/// The same box in `now`, another frame's graph. Nullopt: its level has gone.
auto FindAgain(const Graph& was, const BoxInHand& box, const Graph& now)
    -> std::optional<BoxInHand>;

} // namespace gv::graphview

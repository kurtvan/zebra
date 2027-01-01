#pragma once

// The way wires take: along, up or down, and along again, round nodes and clear of each
// other. Pure.

#include "graphview/Seen.hpp"

#include <vector>

namespace gv::graphview {

/// A wire to route, in its level's own units.
struct WireEnds {
    Vec3 start{}, end{}; //!< Where its pins' outer ends look to be on the wires' plane.
    float leaves{0.0f},
        arrives{0.0f}; //!< How far across it must be clear of the two nodes it joins.
    bool leavesLeft{false}, arrivesFromRight{false}; //!< From or to a node seen from the back.
    int from{-1}, to{-1};                            //!< Those nodes: places in the list of nodes.
    float startHeight{kWirePlane}, endHeight{kWirePlane}; //!< How near the viewer its pins are.

    auto operator==(const WireEnds&) const -> bool = default;
};

/// `covers`: every node's CoverOf.
auto EndsOf(const SeenLevel& seen, const Wire& wire, const std::vector<Rect>& covers) -> WireEnds;

/// A wire's corners, from its start to its end, straight out of the one and into the other.
using Way = std::vector<Vec3>;

/// A way for each wire. One that can't avoid every node, or every other wire, takes the
/// straightest.
auto RouteWires(const std::vector<WireEnds>& wires, const std::vector<Rect>& nodes)
    -> std::vector<Way>;

/// One straight piece of a wire.
struct Piece {
    Vec3 from{}, to{};
};

/// The pieces to draw a way with. The first and last are as near the viewer as their pins, so they
/// pass in front of the side a pin is on, or behind a node whose pin faces away. With the viewer
/// that way (SeenLevel::toward) they look just as they do on the plane.
auto PiecesOf(const Way& way, const WireEnds& wire, Vec3 toward) -> std::vector<Piece>;

/// A broken wire's pieces: short dashes, in place of the whole of it.
auto DashesOf(const std::vector<Piece>& pieces) -> std::vector<Piece>;

/// The place a share (0..1) of the way along.
auto PlaceAlong(const std::vector<Piece>& pieces, float share) -> Vec3;

} // namespace gv::graphview

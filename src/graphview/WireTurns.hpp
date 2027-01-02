#pragma once

// Turning the nodes at the ends of the picked wires, so the pins those go between face the viewer.
// Hands has them, and turns them on top of what R turns every node by. Pure.

#include "graphview/Places.hpp"

#include <vector>

namespace gv::graphview {

/// A node, and the side of it to show.
struct NodeSide {
    int node{0};
    Side side{Side::Front};

    auto operator==(const NodeSide&) const -> bool = default;
};

/// What to show of the nodes at the ends of these wires, by their places in Level::wires: the
/// outputs of the one it comes from, and the inputs of the one it goes into. Inputs win if a node
/// is both. Each node is there once.
auto SidesForWires(const Level& level, const std::vector<int>& wires) -> std::vector<NodeSide>;

/// A node turned further than the others on its level, in quarters.
struct OwnTurn {
    Picked node{};
    float quarters{0.0f};
    float goal{0.0f};
    float speed{0.0f}; //!< A second.
};

/// Has those nodes turn to show `sides`, the shorter way round, with all of the level turned by
/// `turnOfAll` quarters. Any others in `turns` go back to how the level is turned.
void AimTurns(std::vector<OwnTurn>& turns,
              int level,
              const std::vector<NodeSide>& sides,
              float turnOfAll);

/// Turns them on, in even steps. Those that are back with the others are left out.
void StepTurns(std::vector<OwnTurn>& turns, float seconds);

/// How much further than the others this node is turned, in quarters.
auto TurnOf(const std::vector<OwnTurn>& turns, const Picked& node) -> float;

/// The same in `now`, another frame's graph, without the nodes that are gone.
auto FindAgain(const Graph& was, const std::vector<OwnTurn>& turns, const Graph& now)
    -> std::vector<OwnTurn>;

} // namespace gv::graphview

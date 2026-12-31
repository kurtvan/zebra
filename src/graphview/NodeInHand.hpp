#pragma once

// A node being moved: which one, found again in every frame's graph, where the show has it, and
// where the hand does. The show has it moved once, when it's let go. Pure.

#include "graphview/Places.hpp"
#include "graphview/Wishes.hpp"

#include <optional>

namespace gv::graphview {

struct NodeInHand {
    Picked node{};
    Vec3 grabbedAt{};         //!< From its top left corner to the hand, in its level's units.
    float height{0.0f};       //!< How near the viewer the hand has it.
    Vec3 home{};              //!< Its corner where the show has it.
    std::optional<Vec3> at{}; //!< Its corner where the hand has it. Nullopt: not moved yet.
};

/// `node`, taken at this point of its level. Nullopt: it's a group's edge, and that stays put.
auto TakeNode(const Graph& graph, const Picked& node, Vec3 onLevel) -> std::optional<NodeInHand>;

/// It in `now`, another frame's graph, still where the hand has it. Nullopt: it's gone.
auto FindAgain(const Graph& was, const NodeInHand& held, const Graph& now)
    -> std::optional<NodeInHand>;

/// Puts its node where the hand has it, flat on its level.
void PutInHand(Graph& graph, const NodeInHand& held);
/// Puts its node where the show has it.
void PutHome(Graph& graph, const NodeInHand& held);

/// What letting go of it there asks for. Nullopt: it's where it was, to the point.
auto WishFor(const Graph& graph, const NodeInHand& held) -> std::optional<Wish>;

} // namespace gv::graphview

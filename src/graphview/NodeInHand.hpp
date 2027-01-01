#pragma once

// A node being moved: which one, found again in every frame's graph, where the show has it, and
// where the hand does. Several go together, each with its own place under the hand. The show has
// them moved once, when they're let go. Pure.

#include "graphview/Places.hpp"
#include "graphview/Wishes.hpp"

#include <optional>
#include <vector>

namespace gv::graphview {

struct NodeInHand {
    Picked node{};
    Vec3 grabbedAt{};         //!< From its top left corner to the hand, in its level's units.
    float height{0.0f};       //!< How near the viewer the hand has it.
    Vec3 home{};              //!< Its corner where the show has it.
    std::optional<Vec3> at{}; //!< Its corner where the hand has it. Nullopt: not moved yet.
};

/// `nodes`, all on one level, taken by a hand at this point of it. A group's edge stays put, so
/// that's left out.
auto TakeNodes(const Graph& graph, const std::vector<Picked>& nodes, Vec3 onLevel)
    -> std::vector<NodeInHand>;

/// Those in `now`, another frame's graph, still where the hand has them, without those that are
/// gone.
auto FindAgain(const Graph& was, const std::vector<NodeInHand>& held, const Graph& now)
    -> std::vector<NodeInHand>;

/// Puts its node where the hand has it, flat on its level.
void PutInHand(Graph& graph, const NodeInHand& held);
/// Puts its node where the show has it.
void PutHome(Graph& graph, const NodeInHand& held);

/// What letting go of them there asks for. Nullopt: they're where they were, to the point.
auto WishFor(const Graph& graph, const std::vector<NodeInHand>& held) -> std::optional<Wish>;

} // namespace gv::graphview

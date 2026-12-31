// The node being moved. See NodeInHand.hpp.

#include "graphview/NodeInHand.hpp"

#include "graphview/LayOut.hpp"

#include <cmath>

namespace gv::graphview {

namespace {

auto CornerOf(const Node& node) -> Vec3
{
    return node.centre + Vec3{-node.half.x, node.half.y, 0.0f};
}

void PutCorner(Node& node, Vec3 corner)
{
    node.centre = corner + Vec3{node.half.x, -node.half.y, 0.0f};
}

auto NodeOf(Graph& graph, const Picked& picked) -> Node&
{
    return graph.levels[static_cast<std::size_t>(picked.level)]
        .nodes[static_cast<std::size_t>(picked.node)];
}

auto NodeOf(const Graph& graph, const Picked& picked) -> const Node&
{
    return graph.levels[static_cast<std::size_t>(picked.level)]
        .nodes[static_cast<std::size_t>(picked.node)];
}

} // namespace

auto TakeNode(const Graph& graph, const Picked& node, Vec3 onLevel) -> std::optional<NodeInHand>
{
    const Node& taken = NodeOf(graph, node);
    const bool isEdge = taken.id == kInputsNode || taken.id == kOutputsNode;
    if (isEdge)
        return std::nullopt;

    const Vec3 corner = CornerOf(taken);
    return NodeInHand{.node = node,
                      .grabbedAt = onLevel - corner,
                      .height = onLevel.z,
                      .home = corner};
}

auto FindAgain(const Graph& was, const NodeInHand& held, const Graph& now)
    -> std::optional<NodeInHand>
{
    const Picked same = FindAgain(was, held.node, now);
    if (same.node < 0)
        return std::nullopt;

    NodeInHand found = held;
    found.node = same;
    found.home = CornerOf(NodeOf(now, same));
    return found;
}

void PutInHand(Graph& graph, const NodeInHand& held)
{
    if (!held.at)
        return;

    Node& node = NodeOf(graph, held.node);
    PutCorner(node, *held.at);
    node.centre.z = 0.0f;
}

void PutHome(Graph& graph, const NodeInHand& held)
{
    PutCorner(NodeOf(graph, held.node), held.home);
}

auto WishFor(const Graph& graph, const NodeInHand& held) -> std::optional<Wish>
{
    if (!held.at)
        return std::nullopt;

    const CanvasPlace from = OnCanvas(held.home);
    const CanvasPlace to = OnCanvas(*held.at);
    const MoveWish wish{.node = NameOf(graph, held.node),
                        .across = std::round(to.x - from.x),
                        .down = std::round(to.y - from.y)};
    const bool isMoved = wish.across != 0.0f || wish.down != 0.0f;
    return isMoved ? std::optional<Wish>{wish} : std::nullopt;
}

} // namespace gv::graphview

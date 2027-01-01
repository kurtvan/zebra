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

auto TakeNodes(const Graph& graph, const std::vector<Picked>& nodes, Vec3 onLevel)
    -> std::vector<NodeInHand>
{
    std::vector<NodeInHand> taken;
    for (const Picked& node : nodes)
    {
        if (IsGroupEdge(NodeOf(graph, node)))
            continue;

        const Vec3 corner = CornerOf(NodeOf(graph, node));
        taken.push_back(
            {.node = node, .grabbedAt = onLevel - corner, .height = onLevel.z, .home = corner});
    }
    return taken;
}

auto FindAgain(const Graph& was, const std::vector<NodeInHand>& held, const Graph& now)
    -> std::vector<NodeInHand>
{
    std::vector<NodeInHand> found;
    for (const NodeInHand& each : held)
    {
        const Picked same = FindAgain(was, each.node, now);
        if (same.node < 0)
            continue;

        found.push_back(each);
        found.back().node = same;
        found.back().home = CornerOf(NodeOf(now, same));
    }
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

auto WishFor(const Graph& graph, const std::vector<NodeInHand>& held) -> std::optional<Wish>
{
    if (held.empty() || !held.front().at)
        return std::nullopt;

    const CanvasPlace from = OnCanvas(held.front().home);
    const CanvasPlace to = OnCanvas(*held.front().at);
    MoveWish wish{.across = std::round(to.x - from.x), .down = std::round(to.y - from.y)};
    const bool isMoved = wish.across != 0.0f || wish.down != 0.0f;
    if (!isMoved)
        return std::nullopt;

    for (const NodeInHand& each : held)
        wish.nodes.push_back(NameOf(graph, each.node));
    return wish;
}

} // namespace gv::graphview

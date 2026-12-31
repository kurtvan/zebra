// Moving nodes, for both graphs. See NodeMoves.hpp.

#include "app/NodeMoves.hpp"

namespace gv::app {

void MoveNodes(model::Graph& graph, const std::vector<MovedNode>& moved)
{
    for (const MovedNode& each : moved)
    {
        model::Node* node = graph.Find(each.id);
        if (node == nullptr)
            continue;

        node->x = each.x;
        node->y = each.y;
    }
}

void MoveAndWireIn(model::Graph& graph, const MovedNode& moved, const WiredIn& on)
{
    MoveNodes(graph, {moved});
    model::InsertOnWire(graph, on.node, on.wire, on.pins);
}

auto MoveLabel(std::size_t count) -> const char*
{
    return count == 1 ? "Move Node" : "Move Nodes";
}

} // namespace gv::app

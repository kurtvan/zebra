// Deleting nodes and wires, for both graphs. See Deleting.hpp.

#include "app/Deleting.hpp"

namespace gv::app {

auto DeleteLabel(const Deletion& deletion) -> const char*
{
    if (deletion.nodes.empty())
        return deletion.wires.size() == 1 ? kDeleteWireLabel : "Delete Wires";

    return deletion.nodes.size() == 1 ? "Delete Node" : "Delete Nodes";
}

auto LeaveOutWhatStays(const model::Graph& graph, Deletion& wanted)
    -> std::vector<model::GraphError>
{
    std::vector<model::GraphError> errors;
    std::erase_if(wanted.nodes, [&](const std::string& id) {
        const model::Node* node = graph.Find(id);
        if (node == nullptr)
            return true;
        if (node->type != model::NodeType::Viewport)
            return false;

        errors.push_back({id, "The viewport can't be deleted: it's what the scene shows."});
        return true;
    });
    return errors;
}

void DeleteFrom(model::Graph& graph, const Deletion& deletion)
{
    for (const model::Wire& wire : deletion.wires)
        model::Disconnect(graph, wire.toNode, wire.toInput, wire.textureName);

    for (const std::string& node : deletion.nodes)
        model::RemoveNode(graph, node);
}

} // namespace gv::app

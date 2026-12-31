// Duplicating, grouping and ungrouping, for both graphs. See SelectionEdits.hpp.

#include "app/SelectionEdits.hpp"

#include "model/Groups.hpp"
#include "thumbnails/PreviewTriggers.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <algorithm>
#include <iterator>

namespace gv::app {

namespace {

/// Those of `nodes` that are in `graph` and that `isWanted` is true for.
template<typename Wanted>
auto Among(const model::Graph& graph, const std::vector<std::string>& nodes, const Wanted& isWanted)
    -> std::vector<std::string>
{
    std::vector<std::string> found;
    std::ranges::copy_if(nodes, std::back_inserter(found), [&](const std::string& id) {
        const model::Node* node = graph.Find(id);
        return node != nullptr && isWanted(*node);
    });
    return found;
}

} // namespace

auto CopyableAmong(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>
{
    return Among(graph, nodes,
                 [](const model::Node& node) { return node.type != model::NodeType::Viewport; });
}

auto CopyBeside(model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>
{
    constexpr float kAside = 30.f; // canvas units
    return model::DuplicateNodes(graph, nodes, kAside, kAside);
}

auto DuplicateLabel(std::size_t nodes) -> const char*
{
    return nodes == 1 ? "Duplicate Node" : "Duplicate Nodes";
}

auto HasScreenPreview(const model::Node& node) -> bool
{
    return thumbnails::HasPicturePreview(node) || thumbnails::HasPreview(node) ||
           thumbnails::HasObjectPreview(node);
}

auto CanPreview(const model::Node& node) -> bool
{
    return HasScreenPreview(node) || thumbnails::SignalShapeOf(node).has_value();
}

void SetExpanded(model::Graph& graph, const std::vector<std::string>& nodes, bool isExpanded)
{
    for (const std::string& id : nodes)
    {
        if (model::Node* node = graph.Find(id))
            node->expanded = isExpanded;
    }
}

auto ExpandLabel(bool isExpanded, std::size_t nodes) -> const char*
{
    if (nodes == 1)
        return isExpanded ? "Expand Node" : "Collapse Node";

    return isExpanded ? "Expand Nodes" : "Collapse Nodes";
}

void SetPreview(model::Graph& graph, const std::vector<std::string>& nodes, bool isOn)
{
    for (const std::string& id : nodes)
    {
        model::Node* node = graph.Find(id);
        if (node != nullptr && CanPreview(*node))
            node->preview = isOn;
    }
}

auto PreviewLabel(bool isOn, std::size_t nodes) -> const char*
{
    if (nodes == 1)
        return isOn ? "Show Preview" : "Hide Preview";

    return isOn ? "Show Previews" : "Hide Previews";
}

auto WhyNotGrouped(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<model::GraphError>
{
    const model::Node* viewport = graph.Viewport();
    const bool hasViewport = viewport != nullptr && std::ranges::count(nodes, viewport->id) > 0;
    if (!hasViewport)
        return {};

    return {{viewport->id, "The viewport can't go in a group: it's what the scene shows."}};
}

auto GroupsAmong(const model::Graph& graph, const std::vector<std::string>& nodes)
    -> std::vector<std::string>
{
    return Among(graph, nodes,
                 [](const model::Node& node) { return node.type == model::NodeType::Group; });
}

auto UngroupEach(model::Graph& graph, const std::vector<std::string>& groups)
    -> std::vector<std::string>
{
    std::vector<std::string> restored;
    for (const std::string& group : groups)
    {
        const std::vector<std::string> inside = model::UngroupNode(graph, group);
        restored.insert(restored.end(), inside.begin(), inside.end());
    }
    return restored;
}

auto UngroupLabel(std::size_t groups) -> const char*
{
    return groups == 1 ? "Ungroup" : "Ungroup All";
}

} // namespace gv::app

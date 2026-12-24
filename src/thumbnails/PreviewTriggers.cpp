// What makes a node preview stale after an edit (PreviewTriggers.hpp): the part of the graph
// upstream of it.

#include "thumbnails/PreviewTriggers.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <map>
#include <set>

namespace gv::thumbnails {

namespace {

/// `node` and every node wired into it, upstream.
auto UpstreamIds(const model::Graph& graph, const std::string& node) -> std::set<std::string>
{
    std::multimap<std::string, std::string> wiredInto; // to -> from, so the walk is linear
    for (const auto& wire : graph.wires)
        wiredInto.emplace(wire.toNode, wire.fromNode);

    std::set<std::string> seen{node};
    std::vector<std::string> waiting{node};
    while (!waiting.empty())
    {
        const std::string next = waiting.back();
        waiting.pop_back();

        const auto [first, last] = wiredInto.equal_range(next);
        for (auto it = first; it != last; ++it)
        {
            const bool newlyFound = seen.insert(it->second).second;
            if (newlyFound)
                waiting.push_back(it->second);
        }
    }
    return seen;
}

/// `node` as an edit sees it: without its place on the canvas, or whether it's collapsed or
/// previewed.
auto WithoutCanvasState(model::Node node) -> model::Node
{
    node.x = 0.f;
    node.y = 0.f;
    node.expanded = true;
    node.preview = true;
    return node;
}

} // namespace

auto HasPreview(const model::Node& node) -> bool
{
    return PreviewedOutput(node) >= 0;
}

auto HasPicturePreview(const model::Node& node) -> bool
{
    return node.type == model::NodeType::MilkdropPreset;
}

auto PreviewedOutput(const model::Node& node) -> int
{
    const auto outputs = model::Outputs(node);
    const auto field = std::ranges::find(outputs, model::PortKind::Field, &model::OutputDef::kind);
    return field != outputs.end() ? static_cast<int>(field - outputs.begin()) : -1;
}

auto UpstreamPart(const model::Graph& graph, const std::string& node) -> model::Graph
{
    const std::set<std::string> ids = UpstreamIds(graph, node);

    model::Graph part;
    for (const auto& seen : graph.nodes)
    {
        if (ids.contains(seen.id))
            part.nodes.push_back(WithoutCanvasState(seen));
    }
    std::ranges::copy_if(graph.wires, std::back_inserter(part.wires),
                         [&](const model::Wire& wire) { return ids.contains(wire.toNode); });
    return part;
}

auto UpstreamShape(const model::Graph& graph, const std::string& node) -> model::Graph
{
    model::Graph shape = UpstreamPart(graph, node);
    for (auto& seen : shape.nodes)
    {
        for (const auto& param : model::ParamsFor(seen))
        {
            if (param.set != nullptr)
                param.set(seen, param, 0.0f);
        }
        seen.depths.clear();
    }
    return shape;
}

auto EditedNodes(const model::Graph& before,
                 const model::Graph& after,
                 const std::vector<std::string>& nodes) -> std::vector<std::string>
{
    std::vector<std::string> edited;
    for (const auto& node : nodes)
    {
        const bool changed = UpstreamPart(before, node) != UpstreamPart(after, node);
        if (changed)
            edited.push_back(node);
    }
    return edited;
}

auto PreviewKey(const std::string& sceneId, const std::string& node) -> std::string
{
    return sceneId + "/" + node;
}

} // namespace gv::thumbnails

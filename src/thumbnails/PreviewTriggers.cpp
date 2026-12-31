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

/// `node`'s first output that carries `kind`, or -1.
auto FirstOutputOf(const model::Node& node, model::PortKind kind) -> int
{
    const auto outputs = model::Outputs(node);
    const auto found = std::ranges::find(outputs, kind, &model::OutputDef::kind);
    return found != outputs.end() ? static_cast<int>(found - outputs.begin()) : -1;
}

/// The nodes a wire of `graph` that `other` hasn't goes into.
auto RewiredNodes(const model::Graph& graph, const model::Graph& other) -> std::set<std::string>
{
    std::set<std::string> rewired;

    for (const auto& wire : graph.wires)
    {
        const bool isNew = std::ranges::find(other.wires, wire) == other.wires.end();
        if (isNew)
            rewired.insert(wire.toNode);
    }

    return rewired;
}

} // namespace

auto HasPreview(const model::Node& node) -> bool
{
    return PreviewedOutput(node) >= 0;
}

auto HasPicturePreview(const model::Node& node) -> bool
{
    const bool showsField = PreviewedOutput(node) >= 0;
    const bool isViewport = node.type == model::NodeType::Viewport;
    return !showsField && (isViewport || PicturedOutput(node) >= 0);
}

auto PicturedOutput(const model::Node& node) -> int
{
    return FirstOutputOf(node, model::PortKind::Picture);
}

auto HasObjectPreview(const model::Node& node) -> bool
{
    const bool showsOther = HasPreview(node) || HasPicturePreview(node);
    const bool areDots = node.type == model::NodeType::Particles;
    return !showsOther && !areDots && ObjectOutput(node) >= 0;
}

auto ObjectOutput(const model::Node& node) -> int
{
    return FirstOutputOf(node, model::PortKind::Scene3D);
}

auto PreviewedOutput(const model::Node& node) -> int
{
    return FirstOutputOf(node, model::PortKind::Field);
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

auto NodesAfterEdit(const model::Graph& before, const model::Graph& after) -> std::set<std::string>
{
    std::set<std::string> edited = RewiredNodes(after, before);
    edited.merge(RewiredNodes(before, after)); // the wire that's gone went into them

    for (const auto& node : after.nodes)
    {
        const model::Node* old = before.Find(node.id);
        const bool same = old != nullptr && WithoutCanvasState(*old) == WithoutCanvasState(node);

        if (!same)
            edited.insert(node.id);
    }

    return WithDownstream(after, std::move(edited));
}

auto WithDownstream(const model::Graph& graph, std::set<std::string> nodes) -> std::set<std::string>
{
    if (nodes.empty())
        return nodes; // most frames

    std::multimap<std::string, std::string> wiredFrom; // from -> to, so the walk is linear
    for (const auto& wire : graph.wires)
        wiredFrom.emplace(wire.fromNode, wire.toNode);

    std::vector<std::string> waiting(nodes.begin(), nodes.end());

    while (!waiting.empty())
    {
        const std::string next = waiting.back();
        waiting.pop_back();

        const auto [first, last] = wiredFrom.equal_range(next);
        for (auto it = first; it != last; ++it)
        {
            const bool newlyFound = nodes.insert(it->second).second;
            if (newlyFound)
                waiting.push_back(it->second);
        }
    }

    return nodes;
}

auto NodesMovedBySignals(const model::Graph& graph,
                         const model::SignalValues& before,
                         const model::SignalValues& now) -> std::set<std::string>
{
    std::set<std::string> moved;

    for (const auto& node : graph.nodes)
    {
        for (const auto& [param, signal] : model::WiredParams(graph, node))
        {
            const auto old = before.find(signal);
            const auto current = now.find(signal);
            const bool known = old != before.end() && current != now.end();

            if (known && old->second != current->second)
                moved.insert(node.id);
        }
    }

    return WithDownstream(graph, std::move(moved));
}

auto PreviewKey(const std::string& sceneId, const std::string& node) -> std::string
{
    return sceneId + "/" + node;
}

} // namespace gv::thumbnails

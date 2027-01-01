// Adding to what's picked, and taking away. See Picks.hpp.

#include "graphview/Picks.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

auto NodeOf(const Graph& graph, const Picked& picked) -> const Node&
{
    const Level& level = graph.levels[static_cast<std::size_t>(picked.level)];
    return level.nodes[static_cast<std::size_t>(picked.node)];
}

/// Leaves only what can be picked along with nodes on this level.
void KeepNodesOn(const Graph& graph, int level, Picks& picks)
{
    picks.wires.clear();
    std::erase_if(picks.nodes, [&](const Picked& node) {
        return node.level != level || IsGroupEdge(NodeOf(graph, node));
    });
}

/// Leaves only the wires on the level of this one.
void KeepWiresBeside(const PinName& wire, Picks& picks)
{
    picks.nodes.clear();
    std::erase_if(picks.wires,
                  [&](const PinName& each) { return each.node.path != wire.node.path; });
}

} // namespace

auto Picks::Has(const Picked& node) const -> bool
{
    return std::ranges::find(nodes, node) != nodes.end();
}

auto Picks::Has(const PinName& wire) const -> bool
{
    return std::ranges::find(wires, wire) != wires.end();
}

auto Toggled(const Graph& graph, Picks picks, const Picked& node) -> Picks
{
    if (IsGroupEdge(NodeOf(graph, node)))
        return picks;

    KeepNodesOn(graph, node.level, picks);
    const bool wasPicked = std::erase(picks.nodes, node) > 0;
    if (!wasPicked)
        picks.nodes.push_back(node);
    return picks;
}

auto Toggled(Picks picks, const PinName& wire) -> Picks
{
    KeepWiresBeside(wire, picks);
    const bool wasPicked = std::erase(picks.wires, wire) > 0;
    if (!wasPicked)
        picks.wires.push_back(wire);
    return picks;
}

auto Joined(const Graph& graph, Picks picks, const Picks& more) -> Picks
{
    for (const Picked& node : more.nodes)
    {
        if (!picks.Has(node))
            picks = Toggled(graph, std::move(picks), node);
    }
    for (const PinName& wire : more.wires)
    {
        if (!picks.Has(wire))
            picks = Toggled(std::move(picks), wire);
    }
    return picks;
}

auto FindAgain(const Graph& was, const Picks& picks, const Graph& now) -> Picks
{
    Picks found{.wires = picks.wires};
    for (const Picked& node : picks.nodes)
    {
        const Picked same = FindAgain(was, node, now);
        if (same.node >= 0)
            found.nodes.push_back(same);
    }
    return found;
}

} // namespace gv::graphview

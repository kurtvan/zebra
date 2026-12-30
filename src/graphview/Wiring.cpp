// Connecting and unplugging. See Wiring.hpp.

#include "graphview/Wiring.hpp"

#include "graphview/Face.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

auto NodeOf(const Level& level, const Pin& pin) -> const Node&
{
    return level.nodes[static_cast<std::size_t>(pin.node)];
}

auto RowOf(const Level& level, const Pin& pin) -> const Row&
{
    return NodeOf(level, pin).rows[static_cast<std::size_t>(pin.row)];
}

} // namespace

auto PinsOf(const Level& level, int node) -> std::vector<Pin>
{
    const Node& shown = level.nodes[static_cast<std::size_t>(node)];
    std::vector<Pin> pins;
    if (shown.output)
        pins.push_back({node, -1, false});
    for (int row = 0; row < static_cast<int>(shown.rows.size()); ++row)
    {
        const Row& on = shown.rows[static_cast<std::size_t>(row)];
        const bool isHidden = shown.isCollapsed && !on.isWired;
        if (on.input && !isHidden)
            pins.push_back({node, row, true});
        if (on.output && !isHidden)
            pins.push_back({node, row, false});
    }
    return pins;
}

auto CarriedBy(const Level& level, const Pin& pin) -> Carries
{
    if (pin.row < 0)
        return *NodeOf(level, pin).output;

    const Row& row = RowOf(level, pin);
    return pin.isInput ? *row.input : *row.output;
}

auto NameOf(const Level& level, const Pin& pin) -> std::string
{
    if (pin.row >= 0)
        return RowOf(level, pin).name;

    return NodeOf(level, pin).outputName;
}

auto WireInto(const Level& level, const Pin& input) -> int
{
    const auto found = std::ranges::find_if(level.wires, [&](const Wire& wire) {
        return wire.to == input.node && wire.toRow == input.row;
    });
    return found == level.wires.end() ? -1 : static_cast<int>(found - level.wires.begin());
}

auto HasWire(const Level& level, const Pin& pin, int without) -> bool
{
    for (int i = 0; i < static_cast<int>(level.wires.size()); ++i)
    {
        const Wire& wire = level.wires[static_cast<std::size_t>(i)];
        const Pin end =
            pin.isInput ? Pin{wire.to, wire.toRow, true} : Pin{wire.from, wire.fromRow, false};
        if (i != without && end == pin)
            return true;
    }
    return false;
}

auto NodesAlong(const Level& level, int node, bool isDownstream, int without) -> std::vector<bool>
{
    std::vector<bool> isReached(level.nodes.size(), false);
    std::vector<int> toFollow{node};
    while (!toFollow.empty())
    {
        const int here = toFollow.back();
        toFollow.pop_back();
        if (isReached[static_cast<std::size_t>(here)])
            continue;

        isReached[static_cast<std::size_t>(here)] = true;
        for (int i = 0; i < static_cast<int>(level.wires.size()); ++i)
        {
            const Wire& wire = level.wires[static_cast<std::size_t>(i)];
            const int near = isDownstream ? wire.from : wire.to;
            if (i != without && near == here)
                toFollow.push_back(isDownstream ? wire.to : wire.from);
        }
    }
    return isReached;
}

void Connect(Level& level, const Pin& one, const Pin& other)
{
    const Pin& input = one.isInput ? one : other;
    const Pin& output = one.isInput ? other : one;
    std::erase_if(level.wires, [&](const Wire& wire) {
        return wire.to == input.node && wire.toRow == input.row;
    });
    level.wires.push_back({output.node, output.row, input.node, input.row});
    FitToWires(level);
}

void Unplug(Level& level, int wire)
{
    level.wires.erase(level.wires.begin() + wire);
    FitToWires(level);
}

void FitToWires(Level& level)
{
    for (Node& node : level.nodes)
        for (Row& row : node.rows)
            row.hasAmount = row.isWired = false;

    const auto rowAt = [&](int node, int row) -> Row& {
        return level.nodes[static_cast<std::size_t>(node)].rows[static_cast<std::size_t>(row)];
    };
    for (const Wire& wire : level.wires)
    {
        Row& row = rowAt(wire.to, wire.toRow);
        row.isWired = true;
        row.hasAmount = row.setting >= 0 && row.input == Carries::Number;
        if (wire.fromRow >= 0)
            rowAt(wire.from, wire.fromRow).isWired = true;
    }

    for (Node& node : level.nodes)
        LayOutRows(node);
}

auto WiringHistory::WiringOf(const Graph& graph) -> Wiring
{
    Wiring wiring;
    for (const Level& level : graph.levels)
        wiring.push_back(level.wires);
    return wiring;
}

void WiringHistory::Keep(const Graph& graph)
{
    m_before.push_back(WiringOf(graph));
    m_after.clear();
}

void WiringHistory::StepTo(Graph& graph, std::vector<Wiring>& from, std::vector<Wiring>& to)
{
    if (from.empty())
        return;

    to.push_back(WiringOf(graph));
    for (std::size_t i = 0; i < graph.levels.size(); ++i)
    {
        graph.levels[i].wires = from.back()[i];
        FitToWires(graph.levels[i]);
    }
    from.pop_back();
}

void WiringHistory::Undo(Graph& graph)
{
    StepTo(graph, m_before, m_after);
}

void WiringHistory::Redo(Graph& graph)
{
    StepTo(graph, m_after, m_before);
}

} // namespace gv::graphview

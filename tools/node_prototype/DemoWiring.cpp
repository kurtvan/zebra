// The made-up graph's wires. See DemoWiring.hpp.

#include "DemoWiring.hpp"

#include "graphview/Face.hpp"

#include <algorithm>

namespace gv::prototype {

using namespace graphview;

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

auto CanTake(const Level& level, const WireInHand& wire, const Pin& pin) -> bool
{
    const std::vector<bool> loops =
        NodesAlong(level, wire.fixed.node, wire.fixed.isInput, wire.lifted);
    return pin.isInput != wire.fixed.isInput &&
           CarriedBy(level, pin) == CarriedBy(level, wire.fixed) &&
           !loops[static_cast<std::size_t>(pin.node)];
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

} // namespace gv::prototype

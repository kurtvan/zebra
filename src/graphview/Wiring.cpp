// Pins and their wires. See Wiring.hpp.

#include "graphview/Wiring.hpp"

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
        const bool isUnseenSetting = on.isHidden && on.id.starts_with("set:");
        const bool isHidden = (shown.isCollapsed || isUnseenSetting) && !on.isWired;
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

} // namespace gv::graphview

// Taking and dropping wires. See WireInHand.hpp.

#include "graphview/WireInHand.hpp"

namespace gv::graphview {

auto TakeWire(const Level& level, int levelPlace, const Pin& pin) -> WireInHand
{
    WireInHand held{.level = levelPlace, .fixed = pin};
    held.lifted = pin.isInput ? WireInto(level, pin) : -1;
    if (held.lifted >= 0)
    {
        const Wire& wire = level.wires[static_cast<std::size_t>(held.lifted)];
        held.fixed = {wire.from, wire.fromRow, false};
    }
    held.loops = NodesAlong(level, held.fixed.node, held.fixed.isInput, held.lifted);
    return held;
}

auto Accepts(const Level& level, const WireInHand& wire, const Pin& pin) -> bool
{
    return pin.isInput != wire.fixed.isInput &&
           CarriedBy(level, pin) == CarriedBy(level, wire.fixed) &&
           !wire.loops[static_cast<std::size_t>(pin.node)];
}

void DropWire(Graph& graph, const WireInHand& wire, WiringHistory& history)
{
    Level& level = graph.levels[static_cast<std::size_t>(wire.level)];
    if (!wire.over)
    {
        if (wire.lifted < 0)
            return;

        history.Keep(graph);
        Unplug(level, wire.lifted);
        return;
    }

    const bool isBackWhereItWas = wire.lifted >= 0 && WireInto(level, *wire.over) == wire.lifted;
    if (isBackWhereItWas || !Accepts(level, wire, *wire.over))
        return;

    history.Keep(graph);
    const Pin fixed = wire.fixed;
    const Pin to = *wire.over;
    if (wire.lifted >= 0)
        level.wires.erase(level.wires.begin() + wire.lifted);
    Connect(level, fixed, to);
}

} // namespace gv::graphview

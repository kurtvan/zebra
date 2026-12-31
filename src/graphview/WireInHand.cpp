// Taking and dropping wires. See WireInHand.hpp.

#include "graphview/WireInHand.hpp"

#include "graphview/Places.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

auto LevelAt(const Graph& graph, int level) -> const Level&
{
    return graph.levels[static_cast<std::size_t>(level)];
}

/// BlockPin::id.
auto IdOf(const Level& level, const Pin& pin) -> const std::string&
{
    const Node& node = level.nodes[static_cast<std::size_t>(pin.node)];
    return pin.row < 0 ? node.outputId : node.rows[static_cast<std::size_t>(pin.row)].id;
}

/// The input the wire was picked up from.
auto LiftedFrom(const Level& level, const WireInHand& wire) -> Pin
{
    const Wire& lifted = level.wires[static_cast<std::size_t>(wire.lifted)];
    return {lifted.to, lifted.toRow, true};
}

auto FindPinAgain(const Graph& was, int level, const Pin& pin, const Graph& now)
    -> std::optional<Pin>
{
    const Picked node = FindAgain(was, Picked{level, pin.node}, now);
    if (node.node < 0)
        return std::nullopt;

    const Level& fresh = LevelAt(now, node.level);
    const std::string& id = IdOf(LevelAt(was, level), pin);
    const std::vector<Pin> pins = PinsOf(fresh, node.node);
    const auto same = std::ranges::find_if(pins, [&](const Pin& each) {
        return each.isInput == pin.isInput && IdOf(fresh, each) == id;
    });
    return same != pins.end() ? std::optional(*same) : std::nullopt;
}

} // namespace

auto TakeWire(const Level& level, int levelPlace, const Pin& pin) -> WireInHand
{
    WireInHand held{.level = levelPlace, .fixed = pin};
    held.lifted = pin.isInput ? WireInto(level, pin) : -1;
    if (held.lifted >= 0)
    {
        const Wire& wire = level.wires[static_cast<std::size_t>(held.lifted)];
        held.fixed = {wire.from, wire.fromRow, false};
    }
    return held;
}

auto NameOf(const Graph& graph, int level, const Pin& pin) -> PinName
{
    const Level& on = LevelAt(graph, level);
    const std::string& node = on.nodes[static_cast<std::size_t>(pin.node)].id;
    NodeName name = NameOf(graph, Picked{level, pin.node});
    if (node == kInputsNode || node == kOutputsNode)
    {
        name.path.push_back(std::move(name.node));
        name.node = node;
    }
    return {std::move(name), IdOf(on, pin), pin.isInput};
}

auto PinNamed(const Graph& graph, const PinName& name) -> std::optional<PinOnLevel>
{
    const Picked node = FindNode(graph, name.node);
    if (node.node < 0)
        return std::nullopt;

    const Level& level = LevelAt(graph, node.level);
    const std::vector<Pin> pins = PinsOf(level, node.node);
    const auto found = std::ranges::find_if(pins, [&](const Pin& each) {
        return each.isInput == name.isInput && IdOf(level, each) == name.pin;
    });
    return found != pins.end() ? std::optional(PinOnLevel{node.level, *found}) : std::nullopt;
}

auto WishFor(const Graph& graph, const WireInHand& wire, const std::optional<Pin>& pin)
    -> std::optional<Wish>
{
    const auto nameOf = [&](const Pin& each) { return NameOf(graph, wire.level, each); };
    if (wire.lifted < 0)
    {
        if (!pin || *pin == wire.fixed)
            return std::nullopt;
        return ConnectWish{nameOf(wire.fixed), nameOf(*pin)};
    }

    const Pin was = LiftedFrom(LevelAt(graph, wire.level), wire);
    if (pin == was)
        return std::nullopt;

    RewireWish rewire{.was = nameOf(was)};
    if (pin)
        rewire.to = nameOf(*pin);
    return rewire;
}

auto FindAgain(const Graph& was, const WireInHand& wire, const Graph& now)
    -> std::optional<WireInHand>
{
    const auto findAgain = [&](const Pin& pin) { return FindPinAgain(was, wire.level, pin, now); };
    const std::optional<Pin> fixed = findAgain(wire.fixed);
    if (!fixed)
        return std::nullopt;

    WireInHand same{.level = FindLevelAgain(was, wire.level, now),
                    .fixed = *fixed,
                    .loose = wire.loose};
    if (wire.lifted >= 0)
    {
        const std::optional<Pin> from = findAgain(LiftedFrom(LevelAt(was, wire.level), wire));
        same.lifted = from ? WireInto(LevelAt(now, same.level), *from) : -1;
        if (same.lifted < 0)
            return std::nullopt;
    }
    if (wire.over)
        same.over = findAgain(*wire.over);
    return same;
}

} // namespace gv::graphview

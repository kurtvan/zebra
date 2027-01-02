// Pins and their wires. See Wiring.hpp.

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

auto WithArticle(Carries carries) -> const char*
{
    switch (carries)
    {
        case Carries::Picture:
            return "a picture";
        case Carries::Number:
            return "a number";
        case Carries::Audio:
            return "sound";
        case Carries::Object:
            return "a 3D object";
        case Carries::Field:
            return "a field, a number at every point";
    }
    return "";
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
        const bool isOpenPort = IsPort(on) && !shown.isCollapsed;
        const bool isShown = !on.isHidden || on.isWired || isOpenPort;
        if (on.input && isShown)
            pins.push_back({node, row, true});
        if (on.output && isShown)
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

auto KindName(Carries carries) -> std::string
{
    switch (carries)
    {
        case Carries::Picture:
            return "Picture";
        case Carries::Number:
            return "Number";
        case Carries::Audio:
            return "Audio";
        case Carries::Object:
            return "3D object";
        case Carries::Field:
            return "Field";
    }
    return {};
}

auto NameWithKind(const Level& level, const Pin& pin) -> std::string
{
    const std::string name = NameOf(level, pin);
    const std::string kind = KindName(CarriedBy(level, pin));
    return name.empty() || name == kind ? kind : name + ": " + kind;
}

auto DescribePin(const Level& level, const Pin& pin) -> std::string
{
    const std::string name = NameOf(level, pin);
    const std::string does = pin.isInput ? "takes " : "gives ";
    const std::string what = does + WithArticle(CarriedBy(level, pin));
    return (name.empty() ? "This pin" : name) + " " + what;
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

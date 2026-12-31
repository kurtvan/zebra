// Reads and changes a node's colours. See NodeColours.hpp.

#include "model/nodes/NodeColours.hpp"

#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <set>

namespace gv::model {

namespace {

auto ParamAt(const Node& node, int param) -> const ParamDef&
{
    return ParamsFor(node)[static_cast<size_t>(param)];
}

auto ReadParam(const Node& node, int param) -> float
{
    const ParamDef& def = ParamAt(node, param);
    return def.get(node, def);
}

void WriteParam(Node& node, int param, float value)
{
    const ParamDef& def = ParamAt(node, param);
    def.set(node, def, value);
}

/// The index of the setting called `name`, or -1 for null.
auto IndexOf(const Node& node, const char* name) -> int
{
    return name != nullptr ? ParamIndex(node, name) : -1;
}

auto ColourOfSettings(const Node& node, const ColourDef& def) -> NodeColour
{
    NodeColour colour{.name = def.name, .label = def.label, .tooltip = def.tooltip};
    colour.isOnlyHue = def.hue != nullptr;
    colour.brightness = IndexOf(node, def.brightness);
    colour.opacity = IndexOf(node, def.opacity);

    if (colour.isOnlyHue)
        colour.channels[0] = IndexOf(node, def.hue);
    else
        colour.channels = {IndexOf(node, def.red), IndexOf(node, def.green),
                           IndexOf(node, def.blue)};

    colour.undo = ParamAt(node, colour.channels[0]).undo;
    return colour;
}

auto ColourInList(const ColourListDef& def, int index) -> NodeColour
{
    const std::string number = std::to_string(index + 1);
    return {.name = def.name + (" " + number),
            .label = def.label + (" " + number),
            .tooltip = def.tooltip,
            .undo = def.undo,
            .inList = index};
}

} // namespace

auto ColoursOf(const Node& node) -> std::vector<NodeColour>
{
    const NodeDef& def = Def(node.type);
    if (def.coloursFor != nullptr)
        return def.coloursFor(node);

    std::vector<NodeColour> colours;
    for (const ColourDef& colour : def.colours)
        colours.push_back(ColourOfSettings(node, colour));

    const int inList = def.colourList != nullptr ? def.colourList->count(node) : 0;
    for (int index = 0; index < inList; ++index)
        colours.push_back(ColourInList(*def.colourList, index));

    return colours;
}

auto FindColour(const Node& node, const std::string& name) -> std::optional<NodeColour>
{
    const std::vector<NodeColour> colours = ColoursOf(node);
    const auto found = std::ranges::find(colours, name, &NodeColour::name);
    return found != colours.end() ? std::optional(*found) : std::nullopt;
}

auto ReadColour(const Node& node, const NodeColour& colour) -> Rgb
{
    if (colour.inList >= 0)
        return Def(node.type).colourList->get(node, colour.inList);

    const float first = ReadParam(node, colour.channels[0]);
    if (colour.isOnlyHue)
        return ToRgb({.hue = first, .strength = 1.0, .light = 1.0});

    return {first, ReadParam(node, colour.channels[1]), ReadParam(node, colour.channels[2])};
}

void WriteColour(Node& node, const NodeColour& colour, const Rgb& value, const Channels& changed)
{
    if (colour.inList >= 0)
        return Def(node.type).colourList->set(node, colour.inList, value);

    if (colour.isOnlyHue)
    {
        const PickedColour picked = ToPicked(value);
        const bool hasHue = picked.strength > 0.0;
        if (hasHue && changed[0])
            WriteParam(node, colour.channels[0], static_cast<float>(picked.hue));
        return;
    }

    const std::array<float, 3> values{value.red, value.green, value.blue};
    for (size_t channel = 0; channel < values.size(); ++channel)
    {
        if (changed[channel])
            WriteParam(node, colour.channels[channel], values[channel]);
    }
}

auto UnwiredChannels(const Graph& graph, const Node& node, const NodeColour& colour) -> Channels
{
    const auto isUnwired = [&](int param) {
        return param < 0 || graph.WireInto(node.id, ParamInput(node, param)) == nullptr;
    };
    if (colour.isOnlyHue)
    {
        const bool isFree = isUnwired(colour.channels[0]);
        return {isFree, isFree, isFree};
    }
    return {isUnwired(colour.channels[0]), isUnwired(colour.channels[1]),
            isUnwired(colour.channels[2])};
}

namespace {

/// Adds those of `graph` that aren't in `found`, which go by their hex codes in `codes`.
void GatherColours(const Graph& graph, std::set<std::string>& codes, std::vector<Rgb>& found)
{
    for (const Node& node : graph.nodes)
    {
        if (node.type == NodeType::Group) // its colours are those of the nodes inside
        {
            GatherColours(*ParamsOf<GroupParams>(node).inner, codes, found);
            continue;
        }

        for (const NodeColour& colour : ColoursOf(node))
        {
            const Rgb value = ReadColour(node, colour);
            if (!colour.isOnlyHue && codes.insert(ToHex(value)).second)
                found.push_back(value);
        }
    }
}

} // namespace

auto ColoursInScene(const Graph& scene, size_t most) -> std::vector<Rgb>
{
    std::set<std::string> codes;
    std::vector<Rgb> found;
    GatherColours(scene, codes, found);

    found.resize(std::min(found.size(), most));
    return found;
}

} // namespace gv::model

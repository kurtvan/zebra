// Grouping and ungrouping (model/Groups.hpp): the pure edits that collapse nodes into one Group node, with a
// pin for each wire across its edge, and put them back.

#include "model/Groups.hpp"

#include <algorithm>
#include <limits>
#include <set>
#include <tuple>

namespace gv::model {

namespace {

/// The top-left of nodes `ids`: where their group goes.
auto TopLeftOf(const Graph& graph, const std::set<std::string>& ids) -> std::pair<float, float>
{
    float left = std::numeric_limits<float>::max();
    float top = std::numeric_limits<float>::max();

    for (const Node& node : graph.nodes)
    {
        if (!ids.contains(node.id))
            continue;
        left = std::min(left, node.x);
        top = std::min(top, node.y);
    }
    return {left, top};
}

/// The index in `ports` of a port equal to `port`, adding it if there's none.
auto PortIndex(std::vector<GroupPort>& ports, const GroupPort& port) -> int
{
    const auto it = std::ranges::find(ports, port);
    if (it != ports.end())
        return static_cast<int>(it - ports.begin());

    ports.push_back(port);
    return static_cast<int>(ports.size()) - 1;
}

/// Orders `ports` top to bottom by their inner nodes, then by port, so the pins follow the nodes inside.
void SortPortsByPlace(const Graph& inner, std::vector<GroupPort>& ports)
{
    const auto place = [&](const GroupPort& port) {
        const Node* node = inner.Find(port.node);
        const float y = node != nullptr ? node->y : 0.f;
        return std::tuple(y, port.node, port.index, port.texture, port.param);
    };
    std::ranges::stable_sort(ports, {}, place);
}

/// The group's pins, one for each wire across its edge, sorted (SortPortsByPlace).
auto PortsOf(const Graph& graph, const std::set<std::string>& ids, const Graph& inner)
    -> GroupParams
{
    GroupParams params;

    for (const Wire& wire : graph.wires)
    {
        const bool fromInside = ids.contains(wire.fromNode);
        const bool toInside = ids.contains(wire.toNode);

        if (toInside && !fromInside && wire.param.empty())
            PortIndex(params.inputs, {wire.toNode, wire.toInput, wire.textureName});
        else if (toInside && !fromInside)
            PortIndex(params.settings, {wire.toNode, 0, {}, wire.param});
        else if (fromInside && !toInside)
            PortIndex(params.outputs, {wire.fromNode, wire.fromOutput});
    }

    SortPortsByPlace(inner, params.inputs);
    SortPortsByPlace(inner, params.outputs);
    SortPortsByPlace(inner, params.settings);
    return params;
}

/// Moves the depths of `group`'s settings from its inner nodes onto the group, under the sliders' names.
void MoveDepthsOntoGroup(Node& group)
{
    auto& params = ParamsOf<GroupParams>(group);

    for (const GroupPort& setting : params.settings)
    {
        Node* inner = params.inner->Find(setting.node);
        const bool hasDepth = inner != nullptr && inner->depths.contains(setting.param);
        if (!hasDepth)
            continue;

        group.depths[SettingName(setting)] = inner->depths.at(setting.param);
        inner->depths.erase(setting.param);
    }
}

/// The group node for nodes `ids`: them inside, at `at` (positions from it), with the wires between them.
auto MakeGroup(const Graph& graph, const std::set<std::string>& ids, std::pair<float, float> at)
    -> Node
{
    Graph inner;
    for (const Node& node : graph.nodes)
    {
        if (!ids.contains(node.id))
            continue;

        Node moved = node;
        moved.x -= at.first;
        moved.y -= at.second;
        inner.nodes.push_back(std::move(moved));
    }

    for (const Wire& wire : graph.wires)
    {
        if (ids.contains(wire.fromNode) && ids.contains(wire.toNode))
            inner.wires.push_back(wire);
    }

    Node group;
    group.id = UniqueNodeId(graph, NodeType::Group);
    group.type = NodeType::Group;
    group.x = at.first;
    group.y = at.second;

    GroupParams params = PortsOf(graph, ids, inner);
    params.inner = std::move(inner);
    group.params = std::move(params);
    MoveDepthsOntoGroup(group);
    return group;
}

/// A wire across the group's edge, now to or from its pin.
auto WireThroughPin(const std::set<std::string>& ids, const Node& group, Wire wire) -> Wire
{
    const auto& params = ParamsOf<GroupParams>(group);

    if (ids.contains(wire.toNode) && wire.param.empty())
    {
        const GroupPort port{wire.toNode, wire.toInput, wire.textureName};
        wire.toInput =
            static_cast<int>(std::ranges::find(params.inputs, port) - params.inputs.begin());
        wire.textureName.clear();
        wire.toNode = group.id;
    }
    else if (ids.contains(wire.toNode))
    {
        const GroupPort setting{wire.toNode, 0, {}, wire.param};
        const auto index = std::ranges::find(params.settings, setting) - params.settings.begin();
        wire.param = SettingName(setting);
        wire.toInput = static_cast<int>(params.inputs.size() + static_cast<size_t>(index));
        wire.toNode = group.id;
    }

    if (ids.contains(wire.fromNode))
    {
        const GroupPort port{wire.fromNode, wire.fromOutput};
        wire.fromOutput =
            static_cast<int>(std::ranges::find(params.outputs, port) - params.outputs.begin());
        wire.fromNode = group.id;
        wire.outputName = OutputNameOf(group, wire.fromOutput);
    }
    return wire;
}

} // namespace

auto CanGroup(const Graph& graph, const std::vector<std::string>& ids) -> bool
{
    const auto groupable = [&](const std::string& id) {
        const Node* node = graph.Find(id);
        return node != nullptr && node->type != NodeType::Viewport;
    };
    return !ids.empty() && std::ranges::all_of(ids, groupable);
}

auto GroupNodes(Graph& graph, const std::vector<std::string>& ids) -> std::string
{
    if (!CanGroup(graph, ids))
        return {};

    const std::set<std::string> inside(ids.begin(), ids.end());
    const Node group = MakeGroup(graph, inside, TopLeftOf(graph, inside));

    std::vector<Wire> wires;
    for (const Wire& wire : graph.wires)
    {
        const bool between = inside.contains(wire.fromNode) && inside.contains(wire.toNode);
        if (!between)
            wires.push_back(WireThroughPin(inside, group, wire));
    }

    const auto first = std::ranges::find_if(
        graph.nodes, [&](const Node& node) { return inside.contains(node.id); });
    const auto place = first - graph.nodes.begin();
    std::erase_if(graph.nodes, [&](const Node& node) { return inside.contains(node.id); });
    graph.nodes.insert(graph.nodes.begin() + place, group);
    graph.wires = std::move(wires);

    FollowWires(graph);
    return group.id;
}

namespace {

/// Each inner node's id once it's back outside: its own, or a new one if that's taken.
auto IdsOutside(const Graph& graph, const Node& group) -> std::map<std::string, std::string>
{
    Graph placed = graph; // and the inner nodes given ids so far, for UniqueNodeId
    std::map<std::string, std::string> renamed;

    for (const Node& node : ParamsOf<GroupParams>(group).inner->nodes)
    {
        const bool taken = placed.Find(node.id) != nullptr;
        const std::string id = taken ? UniqueNodeId(placed, node.type) : node.id;

        Node stub;
        stub.id = id;
        placed.nodes.push_back(std::move(stub));
        renamed[node.id] = id;
    }
    return renamed;
}

/// The group's inner nodes, back outside: renamed, placed from the group, with its sliders' depths.
auto NodesOutside(const Node& group, const std::map<std::string, std::string>& renamed)
    -> std::vector<Node>
{
    const auto& params = ParamsOf<GroupParams>(group);
    std::vector<Node> nodes;

    for (Node node : params.inner->nodes)
    {
        node.id = renamed.at(node.id);
        node.x += group.x;
        node.y += group.y;
        nodes.push_back(std::move(node));
    }

    for (const GroupPort& setting : params.settings)
    {
        const auto depth = group.depths.find(SettingName(setting));
        const bool inside = renamed.contains(setting.node);
        if (depth == group.depths.end() || !inside)
            continue;

        const auto node = std::ranges::find(nodes, renamed.at(setting.node), &Node::id);
        node->depths[setting.param] = depth->second;
    }
    return nodes;
}

auto PinAt(const std::vector<GroupPort>& pins, int index) -> const GroupPort*
{
    const bool exists = index >= 0 && index < static_cast<int>(pins.size());
    return exists ? &pins[static_cast<size_t>(index)] : nullptr;
}

/// Points `wire`, from the group's output pin, at the inner output. False if the pin leads nowhere.
auto LeadFromPin(const Node& group, const std::map<std::string, std::string>& renamed, Wire& wire)
    -> bool
{
    const auto& params = ParamsOf<GroupParams>(group);
    const GroupPort* pin = PinAt(params.outputs, wire.fromOutput);
    const Node* inner = pin != nullptr ? params.inner->Find(pin->node) : nullptr;
    if (inner == nullptr)
        return false;

    wire.fromNode = renamed.at(pin->node);
    wire.fromOutput = pin->index;
    wire.outputName = OutputNameOf(*inner, pin->index);
    return true;
}

/// Points `wire`, into the group's input pin or slider, at the inner input or setting. False if it leads
/// nowhere.
auto LeadIntoPin(const Node& group, const std::map<std::string, std::string>& renamed, Wire& wire)
    -> bool
{
    const auto& params = ParamsOf<GroupParams>(group);
    const auto setting = std::ranges::find_if(params.settings, [&](const GroupPort& pin) {
        return !wire.param.empty() && SettingName(pin) == wire.param;
    });
    const bool intoSetting = setting != params.settings.end();
    const GroupPort* pin = intoSetting ? &*setting : PinAt(params.inputs, wire.toInput);
    if (pin == nullptr || !renamed.contains(pin->node))
        return false;

    wire.toNode = renamed.at(pin->node);
    wire.toInput = pin->index;
    wire.textureName = pin->texture;
    wire.param = pin->param;
    return true;
}

/// A wire to or from the group, now to or from the inner port its pin stands for. Nullopt if the pin
/// leads nowhere.
auto WireOutside(const Node& group, const std::map<std::string, std::string>& renamed, Wire wire)
    -> std::optional<Wire>
{
    const bool fromGroup = wire.fromNode == group.id;
    if (fromGroup && !LeadFromPin(group, renamed, wire))
        return std::nullopt;

    const bool intoGroup = wire.toNode == group.id;
    if (intoGroup && !LeadIntoPin(group, renamed, wire))
        return std::nullopt;

    return wire;
}

} // namespace

auto UngroupNode(Graph& graph, const std::string& id) -> std::vector<std::string>
{
    const auto found = std::ranges::find(graph.nodes, id, &Node::id);
    if (found == graph.nodes.end() || found->type != NodeType::Group)
        return {};

    const Node group = *found;
    const auto place = found - graph.nodes.begin();
    const auto renamed = IdsOutside(graph, group);

    std::vector<Wire> wires;
    for (const Wire& wire : graph.wires)
    {
        auto outside = WireOutside(group, renamed, wire);
        if (outside)
            wires.push_back(std::move(*outside));
    }
    for (Wire wire : ParamsOf<GroupParams>(group).inner->wires)
    {
        wire.fromNode = renamed.at(wire.fromNode);
        wire.toNode = renamed.at(wire.toNode);
        wires.push_back(std::move(wire));
    }

    std::vector<Node> nodes = NodesOutside(group, renamed);
    std::vector<std::string> ids;
    for (const Node& node : nodes)
        ids.push_back(node.id);

    graph.nodes.erase(graph.nodes.begin() + place);
    graph.nodes.insert(graph.nodes.begin() + place, nodes.begin(), nodes.end());
    graph.wires = std::move(wires);

    FollowWires(graph); // modulation wires find their param's input by name
    return ids;
}

auto ShowsSetting(const Node& group, const std::string& node, const std::string& param) -> bool
{
    const GroupPort setting{node, 0, {}, param};
    return std::ranges::find(ParamsOf<GroupParams>(group).settings, setting) !=
           ParamsOf<GroupParams>(group).settings.end();
}

auto ShowSetting(Node& group, const std::string& node, const std::string& param) -> bool
{
    Node* inner = InnerNode(group, node);
    const bool exists = inner != nullptr && ParamIndex(*inner, param) >= 0;
    if (!exists || ShowsSetting(group, node, param))
        return false;

    const GroupPort setting{node, 0, {}, param};
    ParamsOf<GroupParams>(group).settings.push_back(setting);

    const auto depth = inner->depths.find(param);
    if (depth == inner->depths.end())
        return true;

    group.depths[SettingName(setting)] = depth->second;
    inner->depths.erase(depth);
    return true;
}

auto HideSetting(Node& group, const std::string& node, const std::string& param) -> bool
{
    const GroupPort setting{node, 0, {}, param};
    auto& settings = ParamsOf<GroupParams>(group).settings;
    const auto shown = std::ranges::find(settings, setting);
    if (shown == settings.end())
        return false;

    settings.erase(shown);

    const auto depth = group.depths.find(SettingName(setting));
    Node* inner = InnerNode(group, node);
    if (depth == group.depths.end())
        return true;

    if (inner != nullptr)
        inner->depths[param] = depth->second;
    group.depths.erase(depth);
    return true;
}

} // namespace gv::model

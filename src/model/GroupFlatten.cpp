// The flat graph (model/Groups.hpp): every Group node replaced by the nodes inside it, wired through its
// pins. Validation, signals and the engine work on this, so groups are only a way of showing a graph.

#include "model/Groups.hpp"

#include "model/Performance.hpp"

#include <algorithm>
#include <set>

namespace gv::model {

namespace {

/// One of a group's pins in the flat graph: the inner node's port it leads to.
struct FlatPort {
    std::string node;
    int index{0};
    std::string texture;
    std::string param;
};

/// A group's pins in the flat graph, in the order of its GroupParams lists. Nullopt: the pin leads nowhere.
struct FlatPorts {
    std::vector<std::optional<FlatPort>> inputs;
    std::vector<std::optional<FlatPort>> outputs;
    std::vector<std::optional<FlatPort>> settings;
};

/// A graph being flattened: the flat graph so far, and the pins of the groups laid out in it.
struct Flattening {
    FlatGraph flat;
    std::map<std::string, FlatPorts> groups; //!< By group id.
    std::set<std::string> taken;             //!< Ids used in the flat graph.
};

auto Flattened(const Graph& graph) -> Flattening;

/// `wanted`, or the first of "<wanted>-2", "<wanted>-3"... not in `taken`.
auto FreeId(const std::string& wanted, const std::set<std::string>& taken) -> std::string
{
    std::string id = wanted;
    for (int n = 2; taken.contains(id); ++n)
        id = wanted + "-" + std::to_string(n);
    return id;
}

auto PortAt(const std::vector<std::optional<FlatPort>>& ports, int index) -> std::optional<FlatPort>
{
    const bool exists = index >= 0 && index < static_cast<int>(ports.size());
    return exists ? ports[static_cast<size_t>(index)] : std::nullopt;
}

/// The index of the setting called `name` (SettingName) in `group`'s settings, or -1.
auto SettingIndex(const GroupParams& group, const std::string& name) -> int
{
    const auto it = std::ranges::find_if(
        group.settings, [&](const GroupPort& setting) { return SettingName(setting) == name; });
    return it != group.settings.end() ? static_cast<int>(it - group.settings.begin()) : -1;
}

/// Where a pin of a group leads in the inner graph's flattening, before the inner ids are renamed: the
/// inner node's port, or through a nested group's pin.
auto InnerPort(const Graph& inner,
               const Flattening& innerFlat,
               const GroupPort& port,
               std::vector<std::optional<FlatPort>> FlatPorts::* side) -> std::optional<FlatPort>
{
    const Node* target = inner.Find(port.node);
    if (target == nullptr)
        return std::nullopt;

    if (target->type != NodeType::Group)
        return FlatPort{port.node, port.index, port.texture, port.param};

    const FlatPorts& nested = innerFlat.groups.at(port.node);
    const bool setting = side == &FlatPorts::settings;
    if (!setting)
        return PortAt(nested.*side, port.index);

    return PortAt(nested.settings, SettingIndex(ParamsOf<GroupParams>(*target), port.param));
}

/// Every pin of `side` of `group` in the flat graph: InnerPort with the inner ids renamed.
auto FlatPortsOf(const Node& group,
                 const Flattening& innerFlat,
                 const std::map<std::string, std::string>& renamed,
                 std::vector<GroupPort> GroupParams::* ports,
                 std::vector<std::optional<FlatPort>> FlatPorts::* side)
    -> std::vector<std::optional<FlatPort>>
{
    const auto& params = ParamsOf<GroupParams>(group);
    std::vector<std::optional<FlatPort>> flat;

    for (const GroupPort& port : params.*ports)
    {
        auto found = InnerPort(*params.inner, innerFlat, port, side);
        if (found)
            found->node = renamed.at(found->node);
        flat.push_back(std::move(found));
    }
    return flat;
}

/// Moves `group`'s slider depths onto the inner nodes whose settings the sliders are.
void MoveDepthsInside(const Node& group, const FlatPorts& ports, Graph& flat)
{
    const auto& settings = ParamsOf<GroupParams>(group).settings;

    for (size_t i = 0; i < settings.size(); ++i)
    {
        const auto depth = group.depths.find(SettingName(settings[i]));
        const auto& port = ports.settings[i];
        Node* inner = port ? flat.Find(port->node) : nullptr;

        if (depth == group.depths.end() || inner == nullptr)
            continue;

        inner->depths[port->param] = depth->second;
    }
}

/// Lays `group`'s inner nodes and wires out in `flattening`, with ids not taken yet, and keeps its pins.
void LayOutGroup(Flattening& flattening, const Node& group)
{
    Flattening inner = Flattened(*ParamsOf<GroupParams>(group).inner);
    std::map<std::string, std::string> renamed;

    for (const Node& node : inner.flat.graph.nodes)
    {
        const bool free = !flattening.taken.contains(node.id);
        const std::string id = free ? node.id : FreeId(group.id + "/" + node.id, flattening.taken);
        renamed[node.id] = id;
        flattening.taken.insert(id);
        flattening.flat.origin[id] = group.id;

        Node copy = node;
        copy.id = id;
        flattening.flat.graph.nodes.push_back(std::move(copy));
    }

    for (Wire wire : inner.flat.graph.wires)
    {
        wire.fromNode = renamed.at(wire.fromNode);
        wire.toNode = renamed.at(wire.toNode);
        flattening.flat.graph.wires.push_back(std::move(wire));
    }

    FlatPorts& ports = flattening.groups[group.id];
    ports.inputs = FlatPortsOf(group, inner, renamed, &GroupParams::inputs, &FlatPorts::inputs);
    ports.outputs = FlatPortsOf(group, inner, renamed, &GroupParams::outputs, &FlatPorts::outputs);
    ports.settings =
        FlatPortsOf(group, inner, renamed, &GroupParams::settings, &FlatPorts::settings);
    MoveDepthsInside(group, ports, flattening.flat.graph);
    flattening.flat.groups[group.id] = {std::move(renamed), std::move(inner.flat.groups)};
}

/// Points `wire`, from a group's output pin, at the inner output. False if the pin leads nowhere.
auto LeadFromGroup(const Flattening& flattening, Wire& wire) -> bool
{
    const auto port = PortAt(flattening.groups.at(wire.fromNode).outputs, wire.fromOutput);
    const Node* from = port ? flattening.flat.graph.Find(port->node) : nullptr;
    if (from == nullptr)
        return false;

    wire.fromNode = port->node;
    wire.fromOutput = port->index;
    wire.outputName = OutputNameOf(*from, port->index);
    return true;
}

/// Points `wire`, into a group's input pin or slider, at the inner input or setting. False if it leads
/// nowhere.
auto LeadIntoGroup(const Graph& graph, const Flattening& flattening, Wire& wire) -> bool
{
    const auto& group = ParamsOf<GroupParams>(*graph.Find(wire.toNode));
    const FlatPorts& ports = flattening.groups.at(wire.toNode);
    const bool intoSetting = !wire.param.empty();

    const auto port = intoSetting ? PortAt(ports.settings, SettingIndex(group, wire.param))
                                  : PortAt(ports.inputs, wire.toInput);
    const Node* to = port ? flattening.flat.graph.Find(port->node) : nullptr;
    if (to == nullptr)
        return false;

    wire.toNode = port->node;
    wire.toInput = port->index;
    wire.textureName = port->texture;
    wire.param = port->param;

    if (!intoSetting)
        return true;

    const int param = ParamIndex(*to, port->param);
    wire.toInput = param >= 0 ? ParamInput(*to, param) : -1;
    return param >= 0;
}

/// `wire` of `graph` in the flat graph, or nullopt if it goes through a pin that leads nowhere.
auto FlatWire(const Graph& graph, const Flattening& flattening, Wire wire) -> std::optional<Wire>
{
    const bool fromGroup = flattening.groups.contains(wire.fromNode);
    if (fromGroup && !LeadFromGroup(flattening, wire))
        return std::nullopt;

    const bool intoGroup = flattening.groups.contains(wire.toNode);
    if (intoGroup && !LeadIntoGroup(graph, flattening, wire))
        return std::nullopt;

    return wire;
}

/// The flat ports of every group output, by its SignalKey.
void KeepGroupOutputs(Flattening& flattening)
{
    for (const auto& [group, ports] : flattening.groups)
    {
        for (int output = 0; output < static_cast<int>(ports.outputs.size()); ++output)
        {
            const auto& port = ports.outputs[static_cast<size_t>(output)];
            if (port)
                flattening.flat.outputs[SignalKey(group, output)] = {port->node, port->index};
        }
    }
}

auto Flattened(const Graph& graph) -> Flattening
{
    Flattening flattening;
    for (const Node& node : graph.nodes)
    {
        if (node.type != NodeType::Group)
            flattening.taken.insert(node.id);
    }

    for (const Node& node : graph.nodes)
    {
        if (node.type == NodeType::Group)
        {
            LayOutGroup(flattening, node);
            continue;
        }
        flattening.flat.graph.nodes.push_back(node);
        flattening.flat.origin[node.id] = node.id;
    }

    for (const Wire& wire : graph.wires)
    {
        auto flat = FlatWire(graph, flattening, wire);
        if (flat)
            flattening.flat.graph.wires.push_back(std::move(*flat));
    }

    KeepGroupOutputs(flattening);
    return flattening;
}

/// FlatIdOf in the graph whose groups are `groups`.
auto FlatIdAmong(const std::map<std::string, GroupIds>& groups, std::span<const std::string> path)
    -> std::string
{
    if (path.size() == 1)
        return path.front();

    const GroupIds& group = groups.at(path.front());
    return group.renamed.at(FlatIdAmong(group.groups, path.subspan(1)));
}

} // namespace

auto HasGroups(const Graph& graph) -> bool
{
    return std::ranges::any_of(graph.nodes,
                               [](const Node& node) { return node.type == NodeType::Group; });
}

auto FlattenGroups(const Graph& graph) -> FlatGraph
{
    FlatGraph flat = Flattened(graph).flat;
    flat.graph.missingFiles = graph.missingFiles;
    return flat;
}

auto FlatIdOf(const FlatGraph& flat, std::span<const std::string> path) -> std::string
{
    return FlatIdAmong(flat.groups, path);
}

auto Flatten(const Graph& graph) -> Graph
{
    if (!HasGroups(graph))
        return graph;

    return FlattenGroups(graph).graph;
}

auto FlattenScenes(const Performance& performance) -> Performance
{
    Performance flat = performance;
    for (Scene& scene : flat.scenes)
    {
        if (HasGroups(scene.graph))
            scene.graph = Flatten(scene.graph);
    }
    return flat;
}

auto FlatOutput(const Graph& graph, const std::string& node, int output)
    -> std::optional<std::pair<std::string, int>>
{
    const Node* found = graph.Find(node);
    const bool group = found != nullptr && found->type == NodeType::Group;
    if (!group)
        return std::pair{node, output};

    const FlatGraph flat = FlattenGroups(graph);
    const auto port = flat.outputs.find(SignalKey(node, output));
    if (port == flat.outputs.end())
        return std::nullopt;

    return port->second;
}

auto ValidateGroupedGraph(const Graph& graph) -> std::vector<GraphError>
{
    std::vector<GraphError> errors;
    for (const Node& node : graph.nodes)
    {
        const auto check = Def(node.type).checkParams;
        const bool ownChecks = node.type == NodeType::Group && check != nullptr;
        if (ownChecks)
            check(node, errors);
    }

    const FlatGraph flat = FlattenGroups(graph);
    for (GraphError error : ValidateGraph(flat.graph))
    {
        const auto origin = flat.origin.find(error.nodeId);
        if (origin != flat.origin.end())
            error.nodeId = origin->second;

        const bool known = std::ranges::find(errors, error) != errors.end();
        if (!known)
            errors.push_back(std::move(error));
    }
    return errors;
}

auto EvaluateGroupedSignals(const Graph& graph, const SignalInputs& inputs) -> SignalValues
{
    const FlatGraph flat = FlattenGroups(graph);
    SignalValues values = EvaluateSignals(flat.graph, inputs);

    for (const auto& [key, port] : flat.outputs)
    {
        const auto value = values.find(SignalKey(port.first, port.second));
        if (value != values.end())
            values[key] = value->second;
    }
    return values;
}

} // namespace gv::model

#include "model/Graph.hpp"

#include "model/Groups.hpp"
#include "model/nodes/NodeDef.hpp"

#include <algorithm>
#include <array>
#include <functional>
#include <map>
#include <set>
#include <tuple>

namespace gv::model {

auto Graph::operator==(const Graph& other) const -> bool
{
    if (nodes != other.nodes || wires.size() != other.wires.size() ||
        missingFiles != other.missingFiles)
        return false;

    auto sorted = [](std::vector<Wire> list) {
        std::sort(list.begin(), list.end(), [](const Wire& a, const Wire& b) {
            return std::tie(a.toNode, a.toInput, a.textureName, a.fromNode) < std::tie(b.toNode, b.toInput, b.textureName, b.fromNode);
        });
        return list;
    };
    return sorted(wires) == sorted(other.wires);
}

auto Graph::Find(const std::string& id) const -> const Node*
{
    for (const auto& node : nodes)
    {
        if (node.id == id)
            return &node;
    }
    return nullptr;
}

auto Graph::Find(const std::string& id) -> Node*
{
    for (auto& node : nodes)
    {
        if (node.id == id)
            return &node;
    }
    return nullptr;
}

auto Graph::Viewport() const -> const Node*
{
    for (const auto& node : nodes)
    {
        if (node.type == NodeType::Viewport)
            return &node;
    }
    return nullptr;
}

auto Graph::WireInto(const std::string& node, int input, const std::string& textureName) const -> const Wire*
{
    for (const auto& wire : wires)
    {
        if (wire.toNode == node && WireInput(*this, wire) == input && wire.textureName == textureName)
            return &wire;
    }
    return nullptr;
}

auto Graph::Upstream(const std::string& node, int input, const std::string& textureName) const -> const Node*
{
    const Wire* wire = WireInto(node, input, textureName);
    return wire != nullptr ? Find(wire->fromNode) : nullptr;
}

auto DefaultParams(NodeType type) -> NodeParams
{
    return Def(type).defaults;
}

auto IdPrefix(NodeType type) -> const char*
{
    return Def(type).idPrefix;
}

auto DisplayName(NodeType type) -> const char*
{
    return Def(type).displayName;
}

auto IsEffect(NodeType type) -> bool
{
    return Def(type).effect;
}

auto ChangesPicture(NodeType type) -> bool
{
    return IsEffect(type) || type == NodeType::IsfShader || type == NodeType::Blend ||
           type == NodeType::PlacePicture || type == NodeType::PushPicture;
}

namespace {

/// A single output of each kind, named after it, by PortKind.
constexpr std::array<OutputDef, 5> kSingleOutputs{{
    {"picture", PortKind::Picture},
    {"number", PortKind::Number},
    {"audio", PortKind::Audio},
    {"object", PortKind::Scene3D},
    {"field", PortKind::Field},
}};

} // namespace

auto Outputs(const Node& node) -> std::span<const OutputDef>
{
    const NodeDef& def = Def(node.type);

    if (def.outputsFor != nullptr)
        return def.outputsFor(node);

    const std::optional<PortKind> kind = def.output != nullptr ? def.output(node) : std::nullopt;
    if (!kind)
        return {};

    return {&kSingleOutputs[static_cast<size_t>(*kind)], 1};
}

auto OutputKind(const Node& node, int output) -> std::optional<PortKind>
{
    const auto outputs = Outputs(node);
    const bool exists = output >= 0 && output < static_cast<int>(outputs.size());

    if (!exists)
        return std::nullopt;

    return outputs[static_cast<size_t>(output)].kind;
}

auto OutputIndex(const Node& node, std::string_view name) -> int
{
    const auto outputs = Outputs(node);
    const auto it =
        std::ranges::find_if(outputs, [&](const OutputDef& output) { return name == output.name; });
    return it != outputs.end() ? static_cast<int>(it - outputs.begin()) : -1;
}

auto SignalKey(const std::string& node, int output) -> std::string
{
    if (output == 0)
        return node;

    return node + "." + std::to_string(output);
}

auto SignalKey(const Wire& wire) -> std::string
{
    return SignalKey(wire.fromNode, wire.fromOutput);
}

auto ParamInput(const Node& node, int param) -> int
{
    const NodeDef& def = Def(node.type);
    return (def.inputCount != nullptr ? def.inputCount(node) : 0) + param;
}

auto WireInput(const Graph& graph, const Wire& wire) -> int
{
    const Node* node = wire.param.empty() ? nullptr : graph.Find(wire.toNode);
    const int param = node != nullptr ? ParamIndex(*node, wire.param) : -1;
    return param >= 0 ? ParamInput(*node, param) : wire.toInput;
}

auto InputCount(const Node& node) -> int
{
    return ParamInput(node, static_cast<int>(ParamsFor(node).size()));
}

auto InputKind(const Node& node, int input) -> std::optional<PortKind>
{
    const int target = input - kFirstTargetInput;
    const bool isTarget = target >= 0 && target < Def(node.type).targetInputs;

    if (isTarget)
        return PortKind::Scene3D;

    if (input < 0 || input >= InputCount(node))
        return std::nullopt;

    if (input >= ParamInput(node, 0))
        return PortKind::Number;

    return Def(node.type).inputKind(node, input);
}

namespace {

/// "a picture": what a wire of `kind` carries, for messages.
auto KindName(PortKind kind) -> std::string
{
    switch (kind)
    {
        case PortKind::Picture: return "a picture";
        case PortKind::Number: return "a number";
        case PortKind::Audio: return "audio";
        case PortKind::Scene3D: return "a 3D object";
        case PortKind::Field: return "a field";
    }
    return {};
}

/// "a number (from an LFO or an Envelope)": what an input of `kind` takes, and where it comes from.
auto Takes(PortKind kind) -> std::string
{
    switch (kind)
    {
        case PortKind::Picture: return KindName(kind);
        case PortKind::Number: return "a number (from an LFO or an Envelope)";
        case PortKind::Audio: return "audio (from Audio In or a Band)";
        case PortKind::Scene3D: return "a 3D object (a Box, a Light)";
        case PortKind::Field: return "a field (a number at every point, from Position, Constant or field maths)";
    }
    return {};
}

auto PictureOf(const Graph& graph, const Node& node, std::set<std::string>& seen) -> PictureFrom
{
    if (node.type == NodeType::MilkdropPreset)
        return {false, true};
    if (node.type != NodeType::Switcher)
        return {true, false};
    PictureFrom picture;
    if (!seen.insert(node.id).second)
        return picture; // a loop: ValidateGraph reports it
    for (const auto& wire : graph.wires)
    {
        const Node* from = wire.toNode == node.id ? graph.Find(wire.fromNode) : nullptr;
        if (from == nullptr)
            continue;
        const PictureFrom in = PictureOf(graph, *from, seen);
        picture.video |= in.video;
        picture.preset |= in.preset;
    }
    return picture;
}

// --- Not supported yet ---------------------------------------------------------------------------
// Pictures the engine can't render yet, one rule each, so each of Project E's tickets deletes its own.

/// A switcher of presets into a preset: the presets chained into one are fixed for now.
void CheckPresetNotSwitched(const Node& from, const Node& to, PictureFrom picture, std::vector<GraphError>& errors)
{
    if (to.type == NodeType::MilkdropPreset && from.type == NodeType::Switcher && picture.preset)
        errors.push_back({to.id, Label(to) + ": its inputs take another preset straight, not through a switcher (not supported yet)."});
}

/// A preset's picture through effects into a switcher: a switcher cuts between presets as they are.
void CheckSwitchedPresetHasNoEffects(const Graph& graph, const Node& from, const Node& to, std::vector<GraphError>& errors)
{
    const bool changedBeforeSwitcher = to.type == NodeType::Switcher && ChangesPicture(from.type);

    if (!changedBeforeSwitcher)
        return;

    const Node* start = ChainStart(graph, &from);
    const bool startsAtPreset = start != nullptr && start->type == NodeType::MilkdropPreset;

    if (startsAtPreset)
        errors.push_back({to.id, Label(to) + ": it switches presets as they are, not after effects (not supported yet)."});
}

/// A switcher that cuts between a video and a preset.
void CheckSwitcherDoesNotMix(const Graph& graph, const Node& node, std::vector<GraphError>& errors)
{
    if (node.type != NodeType::Switcher)
        return;
    if (const PictureFrom picture = PictureOf(graph, node); picture.video && picture.preset)
        errors.push_back({node.id, Label(node) + ": it switches videos or presets, not both (not supported yet)."});
}

void CheckNotSupportedYet(const Graph& graph, std::vector<GraphError>& errors)
{
    for (const auto& wire : graph.wires)
    {
        const Node* from = graph.Find(wire.fromNode);
        const Node* to = graph.Find(wire.toNode);
        if (from == nullptr || to == nullptr ||
            OutputKind(*from, wire.fromOutput) != PortKind::Picture ||
            InputKind(*to, wire.toInput) != PortKind::Picture)
            continue; // reported already, or a number
        const PictureFrom picture = PictureOf(graph, *from);
        CheckPresetNotSwitched(*from, *to, picture, errors);
        CheckSwitchedPresetHasNoEffects(graph, *from, *to, errors);
    }
    for (const auto& node : graph.nodes)
        CheckSwitcherDoesNotMix(graph, node, errors);
}

} // namespace

auto PictureOf(const Graph& graph, const Node& node) -> PictureFrom
{
    std::set<std::string> seen;
    return PictureOf(graph, node, seen);
}

auto SwitchesVideos(const Graph& graph, const Node& node) -> bool
{
    if (node.type != NodeType::Switcher)
        return false;
    if (std::any_of(graph.wires.begin(), graph.wires.end(), [&](const Wire& wire) { return wire.toNode == node.id; }))
        return PictureOf(graph, node).video;
    return std::any_of(graph.wires.begin(), graph.wires.end(), [&](const Wire& wire) {
        const Node* to = wire.fromNode == node.id ? graph.Find(wire.toNode) : nullptr;
        return to != nullptr && to->type != NodeType::Viewport && to->type != NodeType::Switcher;
    });
}

namespace {

/// Every node's own rules: a unique id, settings of its kind, depths in range, one viewport.
void CheckNodes(const Graph& graph, std::vector<GraphError>& errors)
{
    if (graph.nodes.size() > static_cast<size_t>(kMaxGraphNodes))
        errors.push_back({"", "A scene can have at most " + std::to_string(kMaxGraphNodes) + " nodes."});

    int viewports = 0;
    std::set<std::string> ids;
    for (const auto& node : graph.nodes)
    {
        if (node.id.empty())
            errors.push_back({"", "A node has no id."});
        else if (!ids.insert(node.id).second)
            errors.push_back({node.id, "Two nodes share the id \"" + node.id + "\"."});

        const NodeDef& def = Def(node.type);
        if (node.params.index() != def.defaults.index())
            errors.push_back({node.id, Label(node) + " has settings of the wrong kind."});
        else if (def.checkParams != nullptr)
            def.checkParams(node, errors);

        for (int param = 0; param < static_cast<int>(def.params.size()); ++param)
        {
            const std::string what =
                std::string(def.params[static_cast<size_t>(param)].name) + " depth";
            CheckRange(errors, node, what.c_str(), DepthOf(node, param), -1.0, 1.0, "-1 and 1");
        }

        if (node.type == NodeType::Viewport && ++viewports > 1)
            errors.push_back({node.id, "There can only be one viewport."});
    }

    if (viewports == 0)
        errors.push_back({"", "There's no viewport."});
}

/// Why an input that takes `takes` can't take `gets`, when one is a field and the other a number.
auto KindHint(PortKind takes, PortKind gets) -> const char*
{
    // A field has a number at every point; a setting takes one. A number goes into a field's settings.
    if (takes == PortKind::Number && gets == PortKind::Field)
        return " A setting takes one number, and a field has one at every point.";
    if (takes == PortKind::Field && gets == PortKind::Number)
        return " Wire the number into a Constant, or into a setting.";
    return "";
}

/// The wire's output exists, its input exists, and they carry the same kind. A picture, 3D or audio
/// output after a node's first isn't supported yet.
void CheckWireKind(const Wire& wire,
                   const Node& from,
                   const Node& to,
                   std::vector<GraphError>& errors)
{
    const std::optional<PortKind> gets = OutputKind(from, wire.fromOutput);
    const std::optional<PortKind> takes = InputKind(to, wire.toInput);

    if (!gets)
    {
        errors.push_back(
            {from.id, Label(from) + " has no output " + std::to_string(wire.fromOutput + 1) + "."});
        return;
    }
    if (!takes)
    {
        errors.push_back(
            {to.id, Label(to) + " has no input " + std::to_string(wire.toInput + 1) + "."});
        return;
    }
    if (*takes != *gets)
    {
        errors.push_back({to.id, Label(to) + ": this input takes " + Takes(*takes) + ", not " +
                                     KindName(*gets) + "." + KindHint(*takes, *gets)});
        return;
    }

    const bool valueOutput = *gets == PortKind::Number || *gets == PortKind::Field;
    if (wire.fromOutput > 0 && !valueOutput)
        errors.push_back(
            {from.id, Label(from) + ": this node's extra outputs aren't supported yet."});
}

/// One wire's rules: its ends exist, its kinds match, a texture name only on texture inputs, and one wire
/// per input (`taken`). False when an end is missing.
auto CheckWire(const Graph& graph,
               const Wire& wire,
               std::set<std::tuple<std::string, int, std::string>>& taken,
               std::vector<GraphError>& errors) -> bool
{
    const Node* from = graph.Find(wire.fromNode);
    const Node* to = graph.Find(wire.toNode);

    if (from == nullptr || to == nullptr)
    {
        errors.push_back({to != nullptr ? to->id : std::string(),
                          "A wire comes from or goes to a node that isn't there."});
        return false;
    }

    CheckWireKind(wire, *from, *to, errors);

    const bool textureInput = wire.toInput == Def(to->type).textureInput;
    if (textureInput && wire.textureName.empty())
        errors.push_back({to->id, "A texture input needs the name of the texture it replaces."});
    else if (!textureInput && !wire.textureName.empty())
        errors.push_back({to->id, "Only texture inputs have a texture name."});

    if (!taken.insert({wire.toNode, wire.toInput, wire.textureName}).second)
        errors.push_back({to->id, Label(*to) + " has two wires into one input."});

    return true;
}

/// Every wire's rules (CheckWire). Returns the wires whose ends exist, for the graph walks after.
auto CheckWires(const Graph& graph, std::vector<GraphError>& errors) -> std::vector<const Wire*>
{
    std::set<std::tuple<std::string, int, std::string>> taken;
    std::vector<const Wire*> usable;

    for (const auto& wire : graph.wires)
    {
        if (CheckWire(graph, wire, taken, errors))
            usable.push_back(&wire);
    }
    return usable;
}

/// The error of the loop that the wire from `id` to `next` closes. One through a Number node (an
/// LFO, an Envelope) says which number would move itself; one of pictures, how to make it work.
auto LoopError(const Graph& graph, const std::string& id, const std::string& next) -> GraphError
{
    for (const Node* end : {graph.Find(next), graph.Find(id)})
    {
        const auto gives = OutputKind(*end);

        if (gives == PortKind::Number)
            return {
                end->id,
                Label(*end) +
                    ": this would make a loop, where its number ends up moving its own settings."};

        if (gives == PortKind::Picture)
            return {next, "This would make a loop. Put a Feedback node in it: it gives the "
                          "picture from one frame ago, so the loop can go round."};
    }

    return {next, "This would make a loop."};
}

/// The nodes each node's `usable` wires go to, without those into a Feedback node: it gives an
/// earlier frame's picture, so a loop through it is fine.
auto ListDownstreamNodes(const Graph& graph, const std::vector<const Wire*>& usable)
    -> std::map<std::string, std::vector<std::string>>
{
    std::map<std::string, std::vector<std::string>> downstream;

    for (const Wire* wire : usable)
    {
        const bool waitsAFrame = graph.Find(wire->toNode)->type == NodeType::Feedback;

        if (!waitsAFrame)
            downstream[wire->fromNode].push_back(wire->toNode);
    }

    return downstream;
}

/// Whether the `usable` wires make a loop: a depth-first search over them (from -> to). Records the
/// first.
auto CheckLoops(const Graph& graph,
                const std::vector<const Wire*>& usable,
                std::vector<GraphError>& errors) -> bool
{
    auto downstream = ListDownstreamNodes(graph, usable);
    std::map<std::string, int> state; // 0 new, 1 on the stack, 2 done
    bool loop = false;

    std::function<void(const std::string&)> visit = [&](const std::string& id) {
        state[id] = 1;

        for (const auto& next : downstream[id])
        {
            if (state[next] == 1 && !loop)
                errors.push_back(LoopError(graph, id, next));

            loop = loop || state[next] == 1;

            if (state[next] == 0)
                visit(next);
        }

        state[id] = 2;
    };

    for (const auto& node : graph.nodes)
    {
        if (state[node.id] == 0)
            visit(node.id);
    }

    return loop;
}

/// Each node type's rules about its place in the graph, on the `usable` wires (with both ends) only.
void CheckPlaces(const Graph& graph,
                 const std::vector<const Wire*>& usable,
                 std::vector<GraphError>& errors)
{
    Graph trimmed; // only made when some wire has a missing end
    const bool allUsable = usable.size() == graph.wires.size();
    if (!allUsable)
    {
        trimmed.nodes = graph.nodes;
        for (const Wire* wire : usable)
            trimmed.wires.push_back(*wire);
    }

    const Graph& wired = allUsable ? graph : trimmed;
    for (const auto& node : graph.nodes)
    {
        const NodeDef& def = Def(node.type);
        const bool rightKind = node.params.index() == def.defaults.index();
        if (def.checkInGraph != nullptr && rightKind)
            def.checkInGraph(wired, node, errors);
    }
}

/// `errors` with each error once, in order.
auto EachOnce(std::vector<GraphError> errors) -> std::vector<GraphError>
{
    std::vector<GraphError> unique;
    for (auto& error : errors)
    {
        if (std::find(unique.begin(), unique.end(), error) == unique.end())
            unique.push_back(std::move(error));
    }
    return unique;
}

} // namespace

auto ValidateGraph(const Graph& graph) -> std::vector<GraphError>
{
    if (HasGroups(graph))
        return ValidateGroupedGraph(graph);

    std::vector<GraphError> errors;

    CheckNodes(graph, errors);
    const std::vector<const Wire*> usable = CheckWires(graph, errors);
    CheckNotSupportedYet(graph, errors);

    const bool loop = CheckLoops(graph, usable, errors);
    if (loop)
        return errors; // The walks below assume none but those through a Feedback.

    CheckPlaces(graph, usable, errors);
    return EachOnce(std::move(errors));
}

auto UniqueNodeId(const Graph& graph, NodeType type) -> std::string
{
    if (type == NodeType::Viewport && graph.Find("viewport") == nullptr)
        return "viewport";
    const std::string prefix = IdPrefix(type);
    for (int n = 1;; ++n)
    {
        std::string candidate = prefix + "-" + std::to_string(n);
        if (graph.Find(candidate) == nullptr)
            return candidate;
    }
}

auto AddNode(Graph& graph, NodeType type, float x, float y) -> std::string
{
    Node node;
    node.id = UniqueNodeId(graph, type);
    node.type = type;
    node.x = x;
    node.y = y;
    node.params = DefaultParams(type);
    graph.nodes.push_back(node);
    return node.id;
}

auto RemoveNode(Graph& graph, const std::string& id) -> bool
{
    auto it = std::find_if(graph.nodes.begin(), graph.nodes.end(), [&](const Node& node) { return node.id == id; });
    if (it == graph.nodes.end() || it->type == NodeType::Viewport)
        return false;
    graph.nodes.erase(it);
    std::erase_if(graph.wires, [&](const Wire& wire) { return wire.fromNode == id || wire.toNode == id; });
    FollowWires(graph);
    return true;
}

auto DuplicateNodes(Graph& graph, const std::vector<std::string>& ids, float dx, float dy) -> std::vector<std::string>
{
    std::map<std::string, std::string> copyOf;
    std::vector<std::string> copies;
    for (const auto& id : ids)
    {
        const Node* original = graph.Find(id);
        if (original == nullptr || original->type == NodeType::Viewport || copyOf.count(id) > 0)
            continue;
        Node copy = *original;
        copy.id = UniqueNodeId(graph, copy.type);
        copy.x += dx;
        copy.y += dy;
        copyOf[id] = copy.id;
        copies.push_back(copy.id);
        graph.nodes.push_back(std::move(copy));
    }
    const std::vector<Wire> wires = graph.wires;
    for (const auto& wire : wires)
    {
        auto to = copyOf.find(wire.toNode);
        if (to == copyOf.end())
            continue; // out to a node that isn't copied
        Wire copy = wire;
        copy.toNode = to->second;
        if (auto from = copyOf.find(wire.fromNode); from != copyOf.end())
            copy.fromNode = from->second;
        graph.wires.push_back(std::move(copy));
    }
    FollowWires(graph);
    return copies;
}

auto OutputNameOf(const Node& from, int output) -> std::string
{
    const auto outputs = Outputs(from);
    const bool several =
        outputs.size() > 1 && output >= 0 && output < static_cast<int>(outputs.size());
    return several ? outputs[static_cast<size_t>(output)].name : "";
}

auto Connect(Graph& graph,
             const std::string& from,
             const std::string& to,
             int input,
             const std::string& textureName,
             int fromOutput) -> bool
{
    const Node* source = graph.Find(from);
    const Node* target = graph.Find(to);
    if (source == nullptr || target == nullptr)
        return false;

    Disconnect(graph, to, input, textureName); // may change the target's inputs (FollowWires)

    Wire wire{from, to, input, textureName};
    wire.fromOutput = fromOutput;
    wire.outputName = OutputNameOf(*source, fromOutput);

    const int param = input - ParamInput(*target, 0);
    const bool intoParam = param >= 0 && param < static_cast<int>(ParamsFor(*target).size());
    if (intoParam)
        wire.param = ParamsFor(*target)[static_cast<size_t>(param)].name;

    graph.wires.push_back(std::move(wire));
    FollowWires(graph);
    return true;
}

auto ConnectErrors(const Graph& graph,
                   const std::string& from,
                   const std::string& to,
                   int input,
                   const std::string& textureName,
                   int fromOutput) -> std::vector<GraphError>
{
    Graph trial = graph;

    if (!Connect(trial, from, to, input, textureName, fromOutput))
        return {{"", "That node isn't there any more."}};

    FollowWires(trial);
    return ValidateGraph(trial);
}

auto Disconnect(Graph& graph, const std::string& to, int input, const std::string& textureName) -> bool
{
    const auto before = graph.wires.size();
    std::erase_if(graph.wires, [&](const Wire& wire) {
        return wire.toNode == to && WireInput(graph, wire) == input && wire.textureName == textureName;
    });
    if (graph.wires.size() == before)
        return false;
    FollowWires(graph);
    return true;
}

namespace {

/// Moves a modulation wire's toInput to its param's input, found by name. False if the param is gone.
auto FollowParam(const Graph& graph, Wire& wire) -> bool
{
    const Node* node = wire.param.empty() ? nullptr : graph.Find(wire.toNode);
    if (node == nullptr)
        return true;

    const int param = ParamIndex(*node, wire.param);
    if (param >= 0)
        wire.toInput = ParamInput(*node, param);
    return param >= 0;
}

/// Moves the wire's fromOutput to its output, found by name. False if the output is gone.
auto FollowOutput(const Graph& graph, Wire& wire) -> bool
{
    const Node* node = wire.outputName.empty() ? nullptr : graph.Find(wire.fromNode);
    if (node == nullptr)
        return true;

    const int output = OutputIndex(*node, wire.outputName);
    if (output >= 0)
        wire.fromOutput = output;
    return output >= 0;
}

} // namespace

void FollowWires(Graph& graph)
{
    for (auto& node : graph.nodes)
    {
        if (const auto follow = Def(node.type).followWires; follow != nullptr)
            follow(graph, node);
    }

    // Wires follow their param and their output by name, after the inputs before them have settled.
    std::erase_if(graph.wires, [&](Wire& wire) {
        const bool paramKept = FollowParam(graph, wire);
        const bool outputKept = FollowOutput(graph, wire);
        return !paramKept || !outputKept;
    });
}

auto PresetsOf(const Graph& graph) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> presets;
    for (const auto& node : Flatten(graph).nodes) // inside groups too
    {
        if (node.type == NodeType::MilkdropPreset)
            presets.push_back(std::get<MilkdropPresetParams>(node.params).path);
    }
    return presets;
}

auto VideoFilesOf(const Graph& graph) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;
    for (const auto& node : Flatten(graph).nodes) // inside groups too
    {
        if (node.type != NodeType::VideoSource)
            continue;

        const auto& source = std::get<VideoSourceParams>(node.params).source;
        const bool hasFile = source.type == VideoSourceType::File && !source.path.empty();
        if (hasFile)
            files.push_back(source.path);
    }
    return files;
}

auto ImageFilesOf(const Graph& graph) -> std::vector<std::filesystem::path>
{
    std::vector<std::filesystem::path> files;

    for (const auto& node : graph.nodes)
    {
        const bool isImage = node.type == NodeType::Image;

        if (isImage && !std::get<ImageParams>(node.params).path.empty())
            files.push_back(std::get<ImageParams>(node.params).path);
    }

    return files;
}

auto PlayerKey(const VideoSource& source) -> std::string
{
    if (source.type == VideoSourceType::Syphon)
        return "syphon:" + source.appName + "\n" + source.serverName;
    if (source.path.empty())
        return {};
    return "file:" + source.path.string() + "\n" + std::to_string(source.startSeconds) + "\n" + std::to_string(static_cast<int>(source.fit));
}

namespace {

constexpr float kAudioInAbove = 200.0f; //!< How far above a preset a new Audio In goes.
constexpr float kAudioInLeft = 240.0f;  //!< And how far left: over the effects before it, clear of its wires.

auto FirstAudioIn(const Graph& graph) -> const Node*
{
    const auto it = std::find_if(graph.nodes.begin(), graph.nodes.end(), [](const Node& node) { return node.type == NodeType::AudioIn; });
    return it != graph.nodes.end() ? &*it : nullptr;
}

} // namespace

auto WireToAudioIn(Graph& graph, const std::string& preset) -> std::string
{
    const Node* node = graph.Find(preset);
    if (node == nullptr)
        return {};
    std::string audioIn;
    if (const Node* existing = FirstAudioIn(graph))
        audioIn = existing->id;
    else
        audioIn = AddNode(graph, NodeType::AudioIn, node->x - kAudioInLeft, node->y - kAudioInAbove);
    Connect(graph, audioIn, preset, kPresetAudioInput);
    return audioIn;
}

auto AddPreset(Graph& graph, float x, float y, const std::filesystem::path& path) -> std::string
{
    const std::string id = AddNode(graph, NodeType::MilkdropPreset, x, y);
    ParamsOf<MilkdropPresetParams>(*graph.Find(id)).path = path;
    WireToAudioIn(graph, id);
    return id;
}

auto WireUpAudio(Graph& graph) -> int
{
    std::vector<std::string> deaf;
    float left = 0.0f;
    float top = 0.0f;
    for (const auto& node : graph.nodes)
    {
        if (node.type != NodeType::MilkdropPreset || graph.WireInto(node.id, kPresetAudioInput) != nullptr)
            continue;
        left = deaf.empty() ? node.x : std::min(left, node.x);
        top = deaf.empty() ? node.y : std::min(top, node.y);
        deaf.push_back(node.id);
    }
    if (deaf.empty())
        return 0;
    if (FirstAudioIn(graph) == nullptr)
        AddNode(graph, NodeType::AudioIn, left - kAudioInLeft, top - kAudioInAbove); // above the topmost preset
    for (const auto& id : deaf)
        WireToAudioIn(graph, id);
    return static_cast<int>(deaf.size());
}

} // namespace gv::model

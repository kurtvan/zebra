// Show files: nodes, wires and graphs read from and written to JSON, in the current format, plus the helpers the
// node definitions share (issues, video sources, video fit; declared in nodes/NodeJson.hpp). Older formats' own
// fields are converted in FormatMigrations.cpp.

#include "model/GraphJson.hpp"

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <optional>
#include <tuple>

namespace gv::model {

using nlohmann::json;

auto JsonError(std::string path, std::string message) -> Issue
{
    return {Issue::Severity::Error, std::move(path), std::move(message)};
}

auto JsonWarning(std::string path, std::string message) -> Issue
{
    return {Issue::Severity::Warning, std::move(path), std::move(message)};
}

auto ParseVideoSource(const json& object, const std::string& path, std::vector<Issue>& issues) -> VideoSource
{
    VideoSource source;
    std::string type = "file";
    ReadField(object, "type", type, path, issues);
    if (type == "file")
    {
        std::string filePath;
        std::string poolId;
        ReadField(object, "path", filePath, path, issues);  // formats 1 and 7 on
        ReadField(object, "video", poolId, path, issues);   // formats 2-6: a pool video, swapped for its file by the loader
        ReadField(object, "name", source.name, path, issues);
        source.type = VideoSourceType::File;
        source.path = poolId.empty() ? std::filesystem::path(filePath) : std::filesystem::path(poolId);
    }
    else if (type == "syphon")
    {
        source.type = VideoSourceType::Syphon;
        ReadField(object, "appName", source.appName, path, issues);
        ReadField(object, "serverName", source.serverName, path, issues);
    }
    else
    {
        issues.push_back(JsonError(path + "/type", "unknown video source type \"" + type + "\" (expected \"file\" or \"syphon\")"));
    }
    return source;
}

namespace {

constexpr const char* kFitNames[] = {"fill", "fit", "stretch"}; // by VideoFit

} // namespace

auto VideoFitName(VideoFit fit) -> const char*
{
    return kFitNames[static_cast<size_t>(fit)];
}

void ReadVideoFit(const json& object, VideoFit& fit, const std::string& path, std::vector<Issue>& issues)
{
    std::string name = VideoFitName(fit);
    ReadField(object, "fit", name, path, issues);
    if (const auto* it = std::ranges::find(kFitNames, name); it != std::end(kFitNames))
        fit = static_cast<VideoFit>(it - std::begin(kFitNames));
    else
        issues.push_back(JsonError(path + "/fit", "unknown fit \"" + name + "\" (expected \"fill\", \"fit\" or \"stretch\")"));
}

namespace {

// --- Writing ---

auto NodeJson(const Node& node) -> json
{
    const NodeDef& def = Def(node.type);
    json object = {{"id", node.id}, {"type", def.jsonName}, {"x", node.x}, {"y", node.y}, {"expanded", node.expanded}};
    if (def.write != nullptr)
        def.write(node, object);
    if (!node.depths.empty())
        object["depths"] = node.depths;
    if (!node.preview)
        object["preview"] = false;
    return object;
}

/// The wire's "input": its param's name for a modulation input, so the wire stays on it when the node's
/// params or inputs change, else the input's name or number.
void WriteWireInput(const Wire& wire, const Graph& graph, json& object)
{
    if (!wire.param.empty())
    {
        object["param"] = wire.param;
        return;
    }

    object["input"] = wire.toInput;
    const Node* to = graph.Find(wire.toNode);
    if (to == nullptr)
        return;

    const auto names = Def(to->type).inputNames;
    const bool named = wire.toInput >= 0 && wire.toInput < static_cast<int>(names.size());
    if (named)
        object["input"] = names[static_cast<size_t>(wire.toInput)];
}

auto WireJson(const Wire& wire, const Graph& graph) -> json
{
    json object = {{"from", wire.fromNode}, {"to", wire.toNode}};

    // Only from a node with several outputs: a missing "output" is the first.
    if (!wire.outputName.empty())
        object["output"] = wire.outputName;

    WriteWireInput(wire, graph, object);

    if (!wire.textureName.empty())
        object["texture"] = wire.textureName;
    return object;
}

// --- Reading ---

auto ParseNode(const json& object, const std::string& path, std::vector<Issue>& issues) -> std::optional<Node>
{
    Node node;
    std::string type;
    ReadField(object, "id", node.id, path, issues);
    ReadField(object, "type", type, path, issues);
    ReadField(object, "x", node.x, path, issues);
    ReadField(object, "y", node.y, path, issues);
    ReadField(object, "expanded", node.expanded, path, issues);
    ReadField(object, "preview", node.preview, path, issues);
    ReadField(object, "depths", node.depths, path, issues);
    const auto known = NodeTypeFromJson(type);
    if (!known)
    {
        issues.push_back(JsonWarning(path + "/type", "unknown node type \"" + type + "\": the node was left out"));
        return std::nullopt;
    }
    node.type = *known;
    const NodeDef& def = Def(node.type);
    node.params = def.defaults;
    if (def.read != nullptr)
        def.read(object, node, path, issues);
    return node;
}

/// Reads the wire's "input": by name (format 3 on) or by number (older files). False when the name is unknown.
auto ReadWireInput(const json& object, const Graph& graph, Wire& wire, const std::string& path, std::vector<Issue>& issues) -> bool
{
    const auto input = object.find("input");
    if (input == object.end() || !input->is_string())
    {
        ReadField(object, "input", wire.toInput, path, issues);
        return true;
    }
    const Node* to = graph.Find(wire.toNode);
    const auto names = to != nullptr ? Def(to->type).inputNames : std::span<const char* const>{};
    const auto it = std::find_if(names.begin(), names.end(), [&](const char* name) { return *input == name; });
    if (it == names.end())
    {
        issues.push_back(JsonWarning(path + "/input", "unknown input \"" + input->get<std::string>() + "\": the wire was left out"));
        return false;
    }
    wire.toInput = static_cast<int>(it - names.begin());
    return true;
}

/// Reads which of `to`'s settings the wire moves: by its "param" name, or, saved by number before params had names,
/// from its input. False when the node has no such setting any more.
auto ReadWireParam(const json& object, const Node& to, Wire& wire, const std::string& path, std::vector<Issue>& issues) -> bool
{
    ReadField(object, "param", wire.param, path, issues);
    if (wire.param.empty())
    {
        if (const int param = wire.toInput - ParamInput(to, 0); param >= 0 && param < static_cast<int>(ParamsFor(to).size()))
            wire.param = ParamsFor(to)[static_cast<size_t>(param)].name;
        return true;
    }
    const int param = ParamIndex(to, wire.param);
    if (param < 0 && Def(to.type).keepsLostParams)
        return true; // FollowWires gives it a param of its own
    if (param < 0)
    {
        issues.push_back(JsonWarning(path + "/param", Label(to) + " has no setting \"" + wire.param + "\" any more: the wire was left out"));
        return false;
    }
    wire.toInput = ParamInput(to, param);
    return true;
}

/// Reads which of `from`'s outputs the wire comes from: by its "output" name, missing for the first. False
/// when the node has no such output any more.
auto ReadWireOutput(const json& object,
                    const Node& from,
                    Wire& wire,
                    const std::string& path,
                    std::vector<Issue>& issues) -> bool
{
    ReadField(object, "output", wire.outputName, path, issues);
    if (wire.outputName.empty())
        return true;

    wire.fromOutput = OutputIndex(from, wire.outputName);
    if (wire.fromOutput >= 0)
        return true;

    issues.push_back(JsonWarning(path + "/output", Label(from) + " has no output \"" +
                                                       wire.outputName +
                                                       "\" any more: the wire was left out"));
    return false;
}

auto ParseWire(const json& object,
               const Graph& graph,
               const std::string& path,
               std::vector<Issue>& issues) -> std::optional<Wire>
{
    Wire wire;
    ReadField(object, "from", wire.fromNode, path, issues);
    ReadField(object, "to", wire.toNode, path, issues);
    ReadField(object, "texture", wire.textureName, path, issues);

    if (!ReadWireInput(object, graph, wire, path, issues))
        return std::nullopt;

    const Node* to = graph.Find(wire.toNode);
    if (to != nullptr && !ReadWireParam(object, *to, wire, path, issues))
        return std::nullopt;

    const Node* from = graph.Find(wire.fromNode);
    if (from != nullptr && !ReadWireOutput(object, *from, wire, path, issues))
        return std::nullopt;

    return wire;
}

} // namespace

auto GraphJson(const Graph& graph) -> json
{
    json nodes = json::array();
    for (const auto& node : graph.nodes)
        nodes.push_back(NodeJson(node));
    // Wires sorted, so saves are stable.
    std::vector<Wire> wires = graph.wires;
    std::sort(wires.begin(), wires.end(), [](const Wire& a, const Wire& b) {
        return std::tie(a.toNode, a.toInput, a.textureName, a.fromNode) < std::tie(b.toNode, b.toInput, b.textureName, b.fromNode);
    });
    json wiresJson = json::array();
    for (const auto& wire : wires)
        wiresJson.push_back(WireJson(wire, graph));
    return {{"nodes", nodes}, {"wires", wiresJson}};
}

auto ParseGraph(const json& object, const std::string& path, std::vector<Issue>& issues) -> Graph
{
    Graph graph;
    if (auto nodes = object.find("nodes"); nodes != object.end() && nodes->is_array())
    {
        for (size_t i = 0; i < nodes->size(); ++i)
        {
            const std::string nodePath = path + "/nodes/" + std::to_string(i);
            if (!(*nodes)[i].is_object())
                issues.push_back(JsonWarning(nodePath, "node must be an object: it was left out"));
            else if (auto node = ParseNode((*nodes)[i], nodePath, issues))
                graph.nodes.push_back(std::move(*node));
        }
    }
    if (auto wires = object.find("wires"); wires != object.end() && wires->is_array())
    {
        for (size_t i = 0; i < wires->size(); ++i)
        {
            const std::string wirePath = path + "/wires/" + std::to_string(i);
            if (!(*wires)[i].is_object())
                issues.push_back(JsonWarning(wirePath, "wire must be an object: it was left out"));
            else if (auto wire = ParseWire((*wires)[i], graph, wirePath, issues))
                graph.wires.push_back(std::move(*wire));
        }
    }
    return graph;
}

} // namespace gv::model

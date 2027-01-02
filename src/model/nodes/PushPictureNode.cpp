// The Push picture node: a picture whose pixels are moved about, sideways and up, each by a field
// or a slider. The engine draws it (engine/PicturePusher); its canvas UI is
// app/nodes/PushPictureNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gv::model::nodes {

namespace {

using P = PushPictureParams;

constexpr const char* kInputNames[] = {"picture", "sideways", "up"};              // in show files
constexpr const char* kEdgeNames[] = {"stretch", "wrap", "mirror", "seeThrough"}; // by PushEdges
constexpr const char* kEdgeLabels[] = {"Stretch", "Wrap round", "Mirror", "See-through"};
constexpr const char* kBlockLabels[] = {"Off", "4 px", "8 px", "16 px", "32 px", "64 px"};
static_assert(std::size(kBlockLabels) == std::size(kPushBlocks));

template<float P::* Field>
auto GetNumber(const Node& node, const ParamDef&) -> float
{
    return ParamsOf<P>(node).*Field;
}

template<float P::* Field>
void SetNumber(Node& node, const ParamDef&, float value)
{
    ParamsOf<P>(node).*Field = value;
}

/// The option nearest `value`, as a wire can land between two.
auto NearestOption(const ParamDef& def, float value) -> int
{
    return static_cast<int>(std::round(std::clamp(value, def.low, def.high)));
}

auto GetEdges(const Node& node, const ParamDef&) -> float
{
    return static_cast<float>(ParamsOf<P>(node).edges);
}

void SetEdges(Node& node, const ParamDef& def, float value)
{
    ParamsOf<P>(node).edges = static_cast<PushEdges>(NearestOption(def, value));
}

/// Where its size is in kPushBlocks; 0, off, for one that isn't there.
auto GetBlock(const Node& node, const ParamDef&) -> float
{
    const auto found = std::ranges::find(kPushBlocks, ParamsOf<P>(node).block);
    return found != std::end(kPushBlocks) ? static_cast<float>(found - kPushBlocks) : 0.0f;
}

void SetBlock(Node& node, const ParamDef& def, float value)
{
    ParamsOf<P>(node).block = kPushBlocks[NearestOption(def, value)];
}

/// Shown while field input `Input` has no wire.
template<int Input>
auto IsUnwired(const Node& node) -> bool
{
    return (ParamsOf<P>(node).wiredFields & (1 << Input)) == 0;
}

constexpr ParamDef kParams[] = {
    {.name = "sideways",
     .label = "Sideways",
     .low = -1.0f,
     .high = 1.0f,
     .get = GetNumber<&P::sideways>,
     .set = SetNumber<&P::sideways>,
     .format = "sideways %.2f",
     .tooltip = "Pushes the whole picture right, or left below 0. Wire a field in to push each "
                "part its own way.",
     .undo = "Change Push Sideways",
     .visible = IsUnwired<kPushSidewaysInput>},
    {.name = "up",
     .label = "Up",
     .low = -1.0f,
     .high = 1.0f,
     .get = GetNumber<&P::up>,
     .set = SetNumber<&P::up>,
     .format = "up %.2f",
     .tooltip = "Pushes the whole picture up, or down below 0. Wire a field in to push each part "
                "its own way.",
     .undo = "Change Push Up",
     .visible = IsUnwired<kPushUpInput>},
    {.name = "amount",
     .label = "Amount",
     .get = GetNumber<&P::amount>,
     .set = SetNumber<&P::amount>,
     .format = "amount %.3f",
     .tooltip = "How far it pushes. 0 leaves the picture as it is. At 1, a push of 1 moves it by "
                "the height of the frame.",
     .undo = "Change Push Amount"},
    {.name = "edges",
     .label = "Edges",
     .high = static_cast<float>(std::size(kEdgeLabels) - 1),
     .get = GetEdges,
     .set = SetEdges,
     .integer = true,
     .tooltip = "What shows where the picture is pushed away from its edge: its edge stretched, "
                "its other side, its mirror image, or nothing.",
     .undo = "Change Push Edges",
     .kind = ParamKind::Choice,
     .options = kEdgeLabels},
    {.name = "blocks",
     .label = "Blocks",
     .high = static_cast<float>(std::size(kBlockLabels) - 1),
     .get = GetBlock,
     .set = SetBlock,
     .integer = true,
     .tooltip = "Pushes the picture in squares this many pixels wide, like a broken video. Off "
                "pushes it smoothly.",
     .undo = "Change Push Blocks",
     .kind = ParamKind::Choice,
     .options = kBlockLabels},
};

/// Marks which field inputs have a wire in (PushPictureParams::wiredFields), so their sliders hide.
void MarkWiredFields(const Graph& graph, Node& node)
{
    auto* params = std::get_if<P>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    params->wiredFields = 0;

    for (const int input : {kPushSidewaysInput, kPushUpInput})
    {
        if (graph.WireInto(node.id, input) != nullptr)
            params->wiredFields |= 1 << input;
    }
}

void CheckPush(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<P>(node);
    CheckParamRanges(kParams, node, errors);

    const bool knownEdges =
        params.edges >= PushEdges::Stretch && params.edges <= PushEdges::SeeThrough;
    const bool knownBlock = std::ranges::find(kPushBlocks, params.block) != std::end(kPushBlocks);

    if (!knownEdges)
        errors.push_back({node.id, Label(node) + ": it has edges Zebra doesn't know."});

    if (!knownBlock)
        errors.push_back({node.id, Label(node) + ": its blocks are 4, 8, 16, 32 or 64 pixels."});
}

void WritePush(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<P>(node);
    object["sideways"] = params.sideways;
    object["up"] = params.up;
    object["amount"] = params.amount;
    object["edges"] = kEdgeNames[static_cast<size_t>(params.edges)];
    object["blocks"] = params.block;
}

void ReadEdges(const nlohmann::json& object,
               PushEdges& edges,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kEdgeNames[static_cast<size_t>(edges)];
    ReadField(object, "edges", name, path, issues);
    const auto found = std::ranges::find(kEdgeNames, name);

    if (found == std::end(kEdgeNames))
    {
        issues.push_back(JsonError(path + "/edges", "unknown option \"" + name + "\""));
        return;
    }

    edges = static_cast<PushEdges>(found - std::begin(kEdgeNames));
}

void ReadPush(const nlohmann::json& object,
              Node& node,
              const std::string& path,
              std::vector<Issue>& issues)
{
    auto& params = ParamsOf<P>(node);
    ReadField(object, "sideways", params.sideways, path, issues);
    ReadField(object, "up", params.up, path, issues);
    ReadField(object, "amount", params.amount, path, issues);
    ReadEdges(object, params.edges, path, issues);
    ReadField(object, "blocks", params.block, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "The picture to push: a video, a preset or any other. What's see-through stays see-through.",
    "How far to push each part right, or left below 0: a field, such as Noise.",
    "How far to push each part up, or down below 0: a field, such as Noise.",
};

constexpr NodeHelp kHelp{
    .what = "Moves the parts of a picture about, each its own way, for ripples, glass or melting.",
    .next = "Wire Noise into Sideways, and an LFO into Amount.",
    .inputs = kInputHelp,
    .outputs = kEffectOutputHelp,
};

/// A picture and two fields in, and the picture with its pixels pushed out.
auto PushPictureDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::PushPicture;
    def.jsonName = "pushPicture";
    def.idPrefix = "push";
    def.displayName = "Push picture";
    def.help = kHelp;
    def.defaults = PushPictureParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return static_cast<int>(std::size(kInputNames)); };
    def.inputKind = [](const Node&, int input) {
        return input == 0 ? PortKind::Picture : PortKind::Field;
    };
    def.inputNames = kInputNames;
    def.params = kParams;
    def.followWires = MarkWiredFields;
    def.checkParams = CheckPush;
    def.write = WritePush;
    def.read = ReadPush;
    return def;
}

} // namespace gv::model::nodes

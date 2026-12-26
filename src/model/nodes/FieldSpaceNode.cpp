// The field space node: one node type, FieldSpace, that does each space operation (Move to Polar),
// its
// params and its saving. The maths is compiled to a shader in field/FieldSpace.cpp, not worked out
// here.

#include "model/nodes/FieldSpaceNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <span>

namespace gv::model {

namespace {

constexpr const char* kOpNames[] = {
    "Move", "Rotate", "Scale", "Offset", "Repeat", "Make periodic", "Polar",
};
constexpr const char* kOpJson[] = {
    "move", "rotate", "scale", "offset", "repeat", "periodic", "polar",
};
static_assert(std::size(kOpNames) == static_cast<size_t>(SpaceOp::Polar) + 1);
static_assert(std::size(kOpJson) == std::size(kOpNames));

template<float FieldSpaceParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<FieldSpaceParams>(node).*Member; };
template<float FieldSpaceParams::* Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) {
    ParamsOf<FieldSpaceParams>(node).*Member = value;
};
/// Shown while field input `Input` has no wire: its number is what the field is there.
template<int Input>
constexpr auto Unwired = [](const Node& node) {
    return (ParamsOf<FieldSpaceParams>(node).wiredFields & (1 << Input)) == 0;
};

/// One setting of an op: `low`..`high`, on one of the node's numbers.
template<float FieldSpaceParams::* Member>
constexpr auto Setting(const char* name,
                       const char* label,
                       const char* format,
                       const char* tooltip,
                       const char* undo,
                       float low,
                       float high) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = low,
            .high = high,
            .get = Get<Member>,
            .set = Set<Member>,
            .format = format,
            .tooltip = tooltip,
            .undo = undo};
}

/// The number Offset's field input `Input` is everywhere while nothing is wired into it.
template<float FieldSpaceParams::* Member, int Input>
constexpr auto Number(const char* name, const char* label, const char* format) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = -10.0f,
            .high = 10.0f,
            .get = Get<Member>,
            .set = Set<Member>,
            .format = format,
            .tooltip = "Wire a field in, or set a number to use everywhere while nothing is wired.",
            .undo = "Change Field Space Input",
            .visible = Unwired<Input>,
            .passThrough = true};
}

// Each op's params: its offset fields' numbers first (field/FieldCompiler makes the rest uniforms,
// in order).
constexpr ParamDef kMove[] = {
    Setting<&FieldSpaceParams::x>("alongX",
                                  "x",
                                  "x %.2f",
                                  "Slides the field right, or left below 0.",
                                  "Change Move",
                                  -10.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::y>("alongY",
                                  "y",
                                  "y %.2f",
                                  "Slides the field up, or down below 0.",
                                  "Change Move",
                                  -10.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::z>("alongZ",
                                  "z",
                                  "z %.2f",
                                  "Slides a 3D field in depth. A 2D field stays the same.",
                                  "Change Move",
                                  -10.0f,
                                  10.0f),
};
constexpr ParamDef kRotate[] = {
    Setting<&FieldSpaceParams::x>("alongX",
                                  "Turn x",
                                  "x %.1f deg",
                                  "Tips the field forwards or back, in degrees. A flat field "
                                  "looks taller the further you tip it, until it turns into "
                                  "stripes.",
                                  "Change Rotate",
                                  -180.0f,
                                  180.0f),
    Setting<&FieldSpaceParams::y>("alongY",
                                  "Turn y",
                                  "y %.1f deg",
                                  "Turns the field to the side, like a door, in degrees. A flat "
                                  "field looks wider the further you turn it, until it turns "
                                  "into stripes.",
                                  "Change Rotate",
                                  -180.0f,
                                  180.0f),
    Setting<&FieldSpaceParams::z>(
        "alongZ",
        "Turn z",
        "z %.1f deg",
        "Turns the field round like a wheel, in degrees.",
        "Change Rotate",
        -180.0f,
        180.0f),
};
constexpr ParamDef kScale[] = {
    Setting<&FieldSpaceParams::x>("alongX",
                                  "Scale x",
                                  "x scaled %.2f",
                                  "How much bigger the field gets sideways. 2 is twice as big.",
                                  "Change Scale",
                                  0.01f,
                                  10.0f),
    Setting<&FieldSpaceParams::y>("alongY",
                                  "Scale y",
                                  "y scaled %.2f",
                                  "How much bigger the field gets up and down. 2 is twice as "
                                  "big.",
                                  "Change Scale",
                                  0.01f,
                                  10.0f),
    Setting<&FieldSpaceParams::z>("alongZ",
                                  "Scale z",
                                  "z scaled %.2f",
                                  "How much bigger the field gets in depth. 2 is twice as big.",
                                  "Change Scale",
                                  0.01f,
                                  10.0f),
};
constexpr ParamDef kOffset[] = {
    Number<&FieldSpaceParams::x, 1>("alongX", "Push x", "x %.2f"),
    Number<&FieldSpaceParams::y, 2>("alongY", "Push y", "y %.2f"),
    Number<&FieldSpaceParams::z, 3>("alongZ", "Push z", "z %.2f"),
    Setting<&FieldSpaceParams::amount>(
        "amount",
        "Amount",
        "push x%.2f",
        "How far the other fields push it. 0 leaves it as it is.",
        "Change Offset Amount",
        -10.0f,
        10.0f),
};
constexpr ParamDef kRepeat[] = {
    Setting<&FieldSpaceParams::x>("alongX",
                                  "Every x",
                                  "x every %.2f",
                                  "How big each tile is sideways. 0 doesn't repeat it that way.",
                                  "Change Repeat",
                                  0.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::y>("alongY",
                                  "Every y",
                                  "y every %.2f",
                                  "How big each tile is up and down. 0 doesn't repeat it that "
                                  "way.",
                                  "Change Repeat",
                                  0.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::z>("alongZ",
                                  "Every z",
                                  "z every %.2f",
                                  "How big each tile is in depth. 0 doesn't repeat it that way.",
                                  "Change Repeat",
                                  0.0f,
                                  10.0f),
    {.name = "mirror",
     .label = "Mirror",
     .low = 0.0f,
     .high = 1.0f,
     .get = Get<&FieldSpaceParams::mirror>,
     .set = Set<&FieldSpaceParams::mirror>,
     .format = "mirror %.0f",
     .integer = true,
     .tooltip = "Flips every other copy, so their edges always match.",
     .undo = "Change Repeat Mirror",
     .kind = ParamKind::Checkbox},
};
constexpr ParamDef kPeriodic[] = {
    Setting<&FieldSpaceParams::x>("alongX",
                                  "Every x",
                                  "x every %.2f",
                                  "How far sideways until the pattern joins up with itself. 0 "
                                  "leaves that way alone.",
                                  "Change Make Periodic",
                                  0.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::y>("alongY",
                                  "Every y",
                                  "y every %.2f",
                                  "How far up and down until the pattern joins up with itself. "
                                  "0 leaves that way alone.",
                                  "Change Make Periodic",
                                  0.0f,
                                  10.0f),
    Setting<&FieldSpaceParams::z>("alongZ",
                                  "Every z",
                                  "z every %.2f",
                                  "How far in depth until the pattern joins up with itself. 0 "
                                  "leaves that way alone.",
                                  "Change Make Periodic",
                                  0.0f,
                                  10.0f),
};
constexpr ParamDef kPolar[] = {
    Setting<&FieldSpaceParams::amount>(
        "amount",
        "Copies",
        "%.0f round",
        "Wraps the field round the centre: left to right goes round, bottom to top goes "
        "outwards. Higher fits more of its width into one circle.",
        "Change Polar Copies",
        1.0f,
        16.0f),
};

auto KnownOp(SpaceOp op) -> bool
{
    return static_cast<size_t>(op) < std::size(kOpNames);
}

auto ParamsOfOp(const Node& node) -> std::span<const ParamDef>
{
    const auto* params = std::get_if<FieldSpaceParams>(&node.params);

    if (params == nullptr || !KnownOp(params->op))
        return {};

    switch (params->op)
    {
        case SpaceOp::Move:
            return kMove;
        case SpaceOp::Rotate:
            return kRotate;
        case SpaceOp::Scale:
            return kScale;
        case SpaceOp::Offset:
            return kOffset;
        case SpaceOp::Repeat:
            return kRepeat;
        case SpaceOp::Periodic:
            return kPeriodic;
        case SpaceOp::Polar:
            return kPolar;
    }
    return {};
}

/// "move, rotate, … or polar": the op names a show file may give.
auto KnownOpsList() -> std::string
{
    std::string list;
    for (size_t i = 0; i < std::size(kOpJson); ++i)
    {
        const bool last = i + 1 == std::size(kOpJson);
        if (i > 0)
            list += last ? " or " : ", ";
        list += kOpJson[i];
    }
    return list;
}

} // namespace

auto SpaceOpName(SpaceOp op) -> const char*
{
    return KnownOp(op) ? kOpNames[static_cast<size_t>(op)] : "Field space";
}

auto SpaceFieldInputCount(SpaceOp op) -> int
{
    return op == SpaceOp::Offset ? 4 : 1;
}

auto FieldSpaceDefaults(SpaceOp op) -> FieldSpaceParams
{
    FieldSpaceParams params;
    params.op = op;

    // Where it can, a new one changes nothing: scaled by 1, pushed by 0.
    switch (op)
    {
        case SpaceOp::Scale:
            params.x = params.y = params.z = 1.0f;
            break;
        case SpaceOp::Repeat:
        case SpaceOp::Periodic:
            params.x = params.y = 1.0f;
            break;
        case SpaceOp::Offset:
            params.amount = 0.5f;
            break;
        default:
            break;
    }
    return params;
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

auto OutputField(const Node&) -> std::optional<PortKind>
{
    return PortKind::Field;
}

auto InputFieldCount(const Node& node) -> int
{
    const auto* params = std::get_if<FieldSpaceParams>(&node.params);
    return params != nullptr ? SpaceFieldInputCount(params->op) : 0;
}

auto InputField(const Node&, int) -> PortKind
{
    return PortKind::Field;
}

auto LabelOfOp(const Node& node) -> std::string
{
    const auto* params = std::get_if<FieldSpaceParams>(&node.params);
    return params != nullptr ? SpaceOpName(params->op) : "Field space";
}

/// Marks which field inputs have a wire in (FieldSpaceParams::wiredFields), so their numbers hide.
void MarkWiredFields(const Graph& graph, Node& node)
{
    auto* params = std::get_if<FieldSpaceParams>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    const int fieldCount = SpaceFieldInputCount(params->op);
    params->wiredFields = 0;
    for (const auto& wire : graph.wires)
    {
        const bool intoThisNode = wire.toNode == node.id && wire.param.empty();
        const bool intoAField = wire.toInput >= 0 && wire.toInput < fieldCount;
        if (intoThisNode && intoAField)
            params->wiredFields |= 1 << wire.toInput;
    }
}

void CheckOpAndRanges(const Node& node, std::vector<GraphError>& errors)
{
    const bool known = KnownOp(ParamsOf<FieldSpaceParams>(node).op);

    if (!known)
        errors.push_back({node.id, Label(node) + ": it doesn't know this operation."});

    CheckParamRanges(ParamsOfOp(node), node, errors);
}

void WriteOpAndParams(const Node& node, nlohmann::json& object)
{
    object["op"] = kOpJson[static_cast<size_t>(ParamsOf<FieldSpaceParams>(node).op)];
    WriteParams(ParamsOfOp(node), node, object);
}

/// The op a show file names, if it's one this version knows.
auto OpNamed(const std::string& name) -> std::optional<SpaceOp>
{
    const auto* found = std::ranges::find(kOpJson, name);

    if (found == std::end(kOpJson))
        return std::nullopt;

    return static_cast<SpaceOp>(found - std::begin(kOpJson));
}

void ReadOpAndParams(const nlohmann::json& object,
                     Node& node,
                     const std::string& path,
                     std::vector<Issue>& issues)
{
    std::string name = kOpJson[0];
    ReadField(object, "op", name, path, issues);

    const std::optional<SpaceOp> op = OpNamed(name);
    if (!op)
    {
        const std::string expected = "(expected " + KnownOpsList() + ")";
        issues.push_back(JsonError(path + "/op", "unknown operation \"" + name + "\" " + expected));
    }

    node.params = FieldSpaceDefaults(op.value_or(SpaceOp::Move));
    ReadParams(ParamsOfOp(node), object, node, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "The field to change: Noise, or any other.",
    "How far to push each point this way: a field, such as Noise.",
};

constexpr NodeHelp kHelpByOp[] = {
    {.what = "Slides a pattern along.",
     .next = "Wire Noise in, and an LFO into x, to make it drift from side to side.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Turns a pattern round its centre.",
     .next = "Wire an LFO into z to turn it back and forth, flat on the screen.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Makes a pattern bigger or smaller: 2 is twice as big, 0.5 is half.",
     .next = "Use a different number for x and y to stretch it.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Bends a pattern by pushing its points along with other fields.",
     .next = "Wire Noise into x and y to make it ripple like water.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Repeats one piece of a pattern over and over, like tiles.",
     .next = "Turn on Mirror to flip every other tile, so the edges meet.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Blends a pattern into itself so its edges join up when it repeats.",
     .next = "Wire Noise in to make it tile without a seam.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Wraps a pattern round the centre, so stripes become rings or rays.",
     .next = "Wire a striped field in, and this into Draw field.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
};

/// The field wired in, looked up somewhere else: slid, turned, stretched, pushed about by other
/// fields,
/// tiled, joined up at its ends or wrapped round a centre.
auto FieldSpaceDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldSpace;
    def.jsonName = "fieldSpace";
    def.idPrefix = "space";
    def.displayName = "Field space";
    def.helpFor = [](const Node& node) {
        return kHelpByOp[static_cast<size_t>(ParamsOf<FieldSpaceParams>(node).op)];
    };
    def.defaults = FieldSpaceParams{};

    def.output = OutputField;
    def.inputCount = InputFieldCount;
    def.inputKind = InputField;
    def.paramsFor = ParamsOfOp;
    def.label = LabelOfOp;
    def.followWires = MarkWiredFields;

    def.checkParams = CheckOpAndRanges;
    def.write = WriteOpAndParams;
    def.read = ReadOpAndParams;
    return def;
}

} // namespace gv::model::nodes

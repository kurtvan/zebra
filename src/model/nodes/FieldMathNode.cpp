// The field maths node: one node type, FieldMath, that does each operation (Add to Length), its
// params and its saving. Each op's maths is compiled to a shader in field/FieldMaths.cpp, not
// worked out here.

#include "model/nodes/FieldMathNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>
#include <optional>
#include <span>

namespace gv::model {

namespace {

constexpr const char* kOpNames[] = {
    "Add",   "Subtract", "Multiply", "Mix",  "Remap", "Clamp", "Smoothstep", "Abs",        "Sign",
    "Floor", "Fract",    "Mod",      "Step", "Min",   "Max",   "Smooth min", "Smooth max", "Pow",
    "Exp",   "Log",      "Sqrt",     "Sin",  "Cos",   "Atan2", "Length",
}; // by FieldOp
constexpr const char* kOpJson[] = {
    "add",   "subtract", "multiply", "mix",  "remap", "clamp", "smoothstep", "abs",       "sign",
    "floor", "fract",    "mod",      "step", "min",   "max",   "smoothMin",  "smoothMax", "pow",
    "exp",   "log",      "sqrt",     "sin",  "cos",   "atan2", "length",
};
static_assert(std::size(kOpNames) == static_cast<size_t>(FieldOp::Length) + 1);
static_assert(std::size(kOpJson) == std::size(kOpNames));

template <float FieldMathParams::*Member>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<FieldMathParams>(node).*Member; };
template <float FieldMathParams::*Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<FieldMathParams>(node).*Member = value; };
/// Shown while field input `Input` has no wire: its number is what the field is there.
template <int Input>
constexpr auto Unwired = [](const Node& node) { return (ParamsOf<FieldMathParams>(node).wiredFields & (1 << Input)) == 0; };

/// The number field input `Input` is everywhere while nothing is wired into it.
template <float FieldMathParams::*Member, int Input>
constexpr auto Number(const char* name, const char* label, const char* format, float low = -10.0f, float high = 10.0f) -> ParamDef
{
    return {.name = name, .label = label, .low = low, .high = high, .get = Get<Member>, .set = Set<Member>, .format = format,
            .tooltip = "Wire a field in, or set a number here to use everywhere while nothing is wired.", .undo = "Change Field Maths Input",
            .visible = Unwired<Input>, .passThrough = true};
}

template <float FieldMathParams::*Member>
constexpr auto Setting(const char* name, const char* label, const char* format, const char* tooltip, const char* undo) -> ParamDef
{
    return {.name = name, .label = label, .low = -10.0f, .high = 10.0f, .get = Get<Member>, .set = Set<Member>, .format = format,
            .tooltip = tooltip, .undo = undo};
}

// Each op's params: its field inputs' numbers first, in input order, then its settings
// (field/FieldCompiler makes them uniforms in this order).
constexpr ParamDef kTwo[] = {
    Number<&FieldMathParams::a, 0>("a", "a", "a %.2f"),
    Number<&FieldMathParams::b, 1>("b", "b", "b %.2f"),
    Number<&FieldMathParams::by, 2>("by", "By", "by %.2f", 0.0f, 1.0f),
};
constexpr ParamDef kInput = Number<&FieldMathParams::a, 0>("a", "Input", "in %.2f");
constexpr ParamDef kRemap[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "From low", "from %.2f", "The lowest number you expect "
                                                                   "in. It becomes Onto low.", "Change Remap Range"),
    Setting<&FieldMathParams::high>("high", "From high", "to %.2f", "The highest number you expect "
                                                                    "in. It becomes Onto high.", "Change Remap Range"),
    Setting<&FieldMathParams::toLow>("toLow", "Onto low", "onto %.2f", "What the lowest number "
                                                                       "becomes.", "Change Remap Range"),
    Setting<&FieldMathParams::toHigh>("toHigh", "Onto high", "to %.2f", "What the highest number "
                                                                        "becomes.", "Change Remap Range"),
};
constexpr ParamDef kClamp[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "Low", "low %.2f", "Numbers below this become this.", "Change Clamp Range"),
    Setting<&FieldMathParams::high>("high", "High", "high %.2f", "Numbers above this become this.", "Change Clamp Range"),
};
constexpr ParamDef kSmoothstep[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "Low", "low %.2f", "Below this the field becomes 0.", "Change Smoothstep Edges"),
    Setting<&FieldMathParams::high>("high", "High", "high %.2f", "Above this the field becomes "
                                                                 "1. Set it lower than Low to "
                                                                 "swap the two.",
                                    "Change Smoothstep Edges"),
};

constexpr ParamDef kStep[] = {
    kInput,
    Setting<&FieldMathParams::low>("edge", "Edge", "edge %.2f",
                                   "Below this the field becomes 0, and from it up 1.",
                                   "Change Step Edge"),
};
constexpr ParamDef kSmooth[] = {
    kTwo[0],
    kTwo[1],
    {.name = "smoothness", .label = "Smoothness", .low = 0.0f, .high = 10.0f,
     .get = Get<&FieldMathParams::smoothness>, .set = Set<&FieldMathParams::smoothness>,
     .format = "smooth %.2f",
     .tooltip = "How widely the two melt together where they meet. 0 is a sharp edge.",
     .undo = "Change Smoothness"},
};
constexpr ParamDef kAtan2[] = {
    Number<&FieldMathParams::a, 0>("a", "y", "y %.2f"),
    Number<&FieldMathParams::b, 1>("b", "x", "x %.2f"),
};
constexpr ParamDef kLength[] = {
    Number<&FieldMathParams::a, 0>("a", "x", "x %.2f"),
    Number<&FieldMathParams::b, 1>("b", "y", "y %.2f"),
    Number<&FieldMathParams::c, 2>("c", "z", "z %.2f"),
};

auto KnownOp(FieldOp op) -> bool
{
    return static_cast<size_t>(op) < std::size(kOpNames);
}

/// The params of an op whose params are its field inputs' numbers, a and b (and by).
auto InputNumbers(FieldOp op) -> std::span<const ParamDef>
{
    const auto count = static_cast<size_t>(FieldInputCount(op));

    if (count == 1)
        return std::span(&kInput, 1);

    return std::span(kTwo).first(count);
}

auto ParamsOfOp(const Node& node) -> std::span<const ParamDef>
{
    const auto* params = std::get_if<FieldMathParams>(&node.params);

    if (params == nullptr || !KnownOp(params->op))
        return {};

    switch (params->op)
    {
        case FieldOp::Remap:
            return kRemap;
        case FieldOp::Clamp:
            return kClamp;
        case FieldOp::Smoothstep:
            return kSmoothstep;
        case FieldOp::Step:
            return kStep;
        case FieldOp::SmoothMin:
        case FieldOp::SmoothMax:
            return kSmooth;
        case FieldOp::Atan2:
            return kAtan2;
        case FieldOp::Length:
            return kLength;
        default:
            break;
    }
    return InputNumbers(params->op);
}

/// "add, subtract, … or length": the op names a show file may give.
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

auto FieldOpName(FieldOp op) -> const char*
{
    return KnownOp(op) ? kOpNames[static_cast<size_t>(op)] : "Field maths";
}

auto FieldInputCount(FieldOp op) -> int
{
    switch (op)
    {
        case FieldOp::Add:
        case FieldOp::Subtract:
        case FieldOp::Multiply:
        case FieldOp::Mod:
        case FieldOp::Min:
        case FieldOp::Max:
        case FieldOp::SmoothMin:
        case FieldOp::SmoothMax:
        case FieldOp::Pow:
        case FieldOp::Atan2:
            return 2;
        case FieldOp::Mix:
        case FieldOp::Length:
            return 3;
        default:
            break;
    }
    return 1;
}

auto FieldMathDefaults(FieldOp op) -> FieldMathParams
{
    FieldMathParams params;
    params.op = op;

    // Where it can, a new one changes nothing: times 1, the log of 1.
    switch (op)
    {
        case FieldOp::Multiply:
            params.a = params.b = 1.0f;
            break;
        case FieldOp::Mix:
        case FieldOp::Mod:
        case FieldOp::Atan2:
            params.b = 1.0f;
            break;
        case FieldOp::Pow:
            params.b = 2.0f;
            break;
        case FieldOp::Log:
            params.a = 1.0f;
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
    const auto* params = std::get_if<FieldMathParams>(&node.params);
    return params != nullptr ? FieldInputCount(params->op) : 0;
}

auto InputField(const Node&, int) -> PortKind
{
    return PortKind::Field;
}

auto LabelOfOp(const Node& node) -> std::string
{
    const auto* params = std::get_if<FieldMathParams>(&node.params);
    return params != nullptr ? FieldOpName(params->op) : "Field maths";
}

/// Marks which field inputs have a wire in (FieldMathParams::wiredFields), so their numbers hide.
void MarkWiredFields(const Graph& graph, Node& node)
{
    auto* params = std::get_if<FieldMathParams>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    const int fieldCount = FieldInputCount(params->op);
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
    const bool known = KnownOp(ParamsOf<FieldMathParams>(node).op);

    if (!known)
        errors.push_back({node.id, Label(node) + ": it doesn't know this operation."});

    CheckParamRanges(ParamsOfOp(node), node, errors);
}

void WriteOpAndParams(const Node& node, nlohmann::json& object)
{
    object["op"] = kOpJson[static_cast<size_t>(ParamsOf<FieldMathParams>(node).op)];
    WriteParams(ParamsOfOp(node), node, object);
}

/// The op a show file names, if it's one this version knows.
auto OpNamed(const std::string& name) -> std::optional<FieldOp>
{
    const auto* found = std::ranges::find(kOpJson, name);

    if (found == std::end(kOpJson))
        return std::nullopt;

    return static_cast<FieldOp>(found - std::begin(kOpJson));
}

void ReadOpAndParams(const nlohmann::json& object,
                     Node& node,
                     const std::string& path,
                     std::vector<Issue>& issues)
{
    std::string name = kOpJson[0];
    ReadField(object, "op", name, path, issues);

    const std::optional<FieldOp> op = OpNamed(name);
    if (!op)
    {
        const std::string expected = "(expected " + KnownOpsList() + ")";
        issues.push_back(JsonError(path + "/op", "unknown operation \"" + name + "\" " + expected));
    }

    node.params = FieldMathDefaults(op.value_or(FieldOp::Add));
    ReadParams(ParamsOfOp(node), object, node, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "A field for this number. With nothing wired in, the number set here is used at every "
    "point.",
};

constexpr const char* kSeeIt = "Wire it into Draw field to see what it does.";
constexpr const char* kSeeShape = "Wire it into Field shape to see it in 3D.";

constexpr NodeHelp kHelpByOp[] = {
    {.what = "Adds two fields together, so both patterns show.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Takes field b away from field a, at every point.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Multiplies two fields. Where one is 0 so is the result, so one can hide parts of "
             "the other.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Blends field a into field b. By says how much at each point: 0 is all a, 1 is all "
             "b.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Moves a field's numbers from one range to another, such as -1 to 1 becoming 0 to "
             "1.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Keeps a field's numbers between a low and a high. Anything past them is cut flat.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Gives a field a soft edge: 0 below Low, 1 above High, and a smooth slope between.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Turns the numbers below 0 positive, which folds a smooth pattern into sharp "
             "creases.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Cuts a field into flat areas: 1 where it's above 0, -1 where it's below.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Rounds down to whole numbers, which cuts a slope into steps, like terraces.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Keeps what's left after rounding down, which turns a slope into stripes that "
             "repeat.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Starts again from 0 every time field a climbs by b, which makes a slope repeat.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Gives a field a hard edge: 0 below Edge, 1 above it.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Keeps the lower of two fields at each point. Two shapes become one, joined.",
     .next = kSeeShape,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Keeps the higher of two fields at each point. Only where two shapes overlap is "
             "left.",
     .next = kSeeShape,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Joins two shapes and melts them together where they meet, like drops of water.",
     .next = kSeeShape,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Keeps only where two shapes overlap, with soft edges.",
     .next = kSeeShape,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Bends a field by a power. A b above 1 darkens its middle, and one below 1 lightens "
             "it.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Makes a slope climb faster and faster.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Makes a slope climb more and more slowly.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Takes the square root, which lifts low numbers the most. Below 0 it gives 0.",
     .next = kSeeIt,
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Turns a slope into smooth waves between -1 and 1.",
     .next = "For stripes, wire in Position x times 10, and wire this into Draw field.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Turns a slope into smooth waves between -1 and 1, starting at the top of a wave.",
     .next = "For stripes, wire in Position x times 10, and wire this into Draw field.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "Which way each point lies from the centre, as an angle, like a clock hand going "
             "round.",
     .next = "Wire Position y into y, Position x into x, and this into Draw field.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
    {.what = "How far each point is from the centre.",
     .next = "For rings, wire Position x and Position y in, then Multiply it by 10, then Sin.",
     .inputs = kInputHelp,
     .outputs = kFieldOutputHelp},
};

/// A field worked out at each point from the fields wired into it (or numbers set on its inputs):
/// their sum, product, mix, minimum or angle, say, or one field remapped, rounded, wrapped or put
/// through a sine.
auto FieldMathDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldMath;
    def.jsonName = "fieldMath";
    def.idPrefix = "field";
    def.displayName = "Field maths";
    def.helpFor = [](const Node& node) {
        return kHelpByOp[static_cast<size_t>(ParamsOf<FieldMathParams>(node).op)];
    };
    def.defaults = FieldMathParams{};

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

#include "model/nodes/FieldMathNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>
#include <span>

namespace gv::model {

namespace {

constexpr const char* kOpNames[] = {"Add", "Subtract", "Multiply", "Mix", "Remap", "Clamp", "Smoothstep"}; // by FieldOp
constexpr const char* kOpJson[] = {"add", "subtract", "multiply", "mix", "remap", "clamp", "smoothstep"};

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

constexpr ParamDef kTwo[] = {
    Number<&FieldMathParams::a, 0>("a", "a", "a %.2f"),
    Number<&FieldMathParams::b, 1>("b", "b", "b %.2f"),
    Number<&FieldMathParams::by, 2>("by", "By", "by %.2f", 0.0f, 1.0f),
};
constexpr ParamDef kInput = Number<&FieldMathParams::a, 0>("a", "Input", "in %.2f");
constexpr ParamDef kRemap[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "From low", "from %.2f", "This number becomes the low end of the new range.", "Change Remap Range"),
    Setting<&FieldMathParams::high>("high", "From high", "to %.2f", "This number becomes the high end of the new range.", "Change Remap Range"),
    Setting<&FieldMathParams::toLow>("toLow", "Onto low", "onto %.2f", "The new range's low end.", "Change Remap Range"),
    Setting<&FieldMathParams::toHigh>("toHigh", "Onto high", "to %.2f", "The new range's high end.", "Change Remap Range"),
};
constexpr ParamDef kClamp[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "Low", "low %.2f", "Numbers below this become this.", "Change Clamp Range"),
    Setting<&FieldMathParams::high>("high", "High", "high %.2f", "Numbers above this become this.", "Change Clamp Range"),
};
constexpr ParamDef kSmoothstep[] = {
    kInput,
    Setting<&FieldMathParams::low>("low", "Low", "low %.2f", "Below this, the field is 0.", "Change Smoothstep Edges"),
    Setting<&FieldMathParams::high>("high", "High", "high %.2f", "Above this, the field is 1. Lower than low turns it round.",
                                    "Change Smoothstep Edges"),
};

auto KnownOp(FieldOp op) -> bool
{
    return static_cast<size_t>(op) < std::size(kOpNames);
}

auto ParamsOfOp(const Node& node) -> std::span<const ParamDef>
{
    const auto* params = std::get_if<FieldMathParams>(&node.params);
    if (params == nullptr || !KnownOp(params->op))
        return {};
    switch (params->op)
    {
        case FieldOp::Mix: return kTwo;
        case FieldOp::Remap: return kRemap;
        case FieldOp::Clamp: return kClamp;
        case FieldOp::Smoothstep: return kSmoothstep;
        default: break;
    }
    return std::span(kTwo).first(2);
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
        case FieldOp::Multiply: return 2;
        case FieldOp::Mix: return 3;
        default: break;
    }
    return 1;
}

auto FieldMathDefaults(FieldOp op) -> FieldMathParams
{
    FieldMathParams params;
    params.op = op;
    if (op == FieldOp::Multiply)
        params.a = params.b = 1.0f;
    if (op == FieldOp::Mix)
        params.b = 1.0f;
    return params;
}

} // namespace gv::model

namespace gv::model::nodes {

/// A field worked out at each point from the fields wired into it (or numbers set on its inputs): their sum,
/// difference, product or mix, or one field remapped, clamped or smoothstepped.
auto FieldMathDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldMath;
    def.jsonName = "fieldMath";
    def.idPrefix = "field";
    def.displayName = "Field maths";
    def.defaults = FieldMathParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.inputCount = [](const Node& node) {
        const auto* params = std::get_if<FieldMathParams>(&node.params);
        return params != nullptr ? FieldInputCount(params->op) : 0;
    };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
    def.paramsFor = ParamsOfOp;
    def.label = [](const Node& node) -> std::string {
        const auto* params = std::get_if<FieldMathParams>(&node.params);
        return params != nullptr ? FieldOpName(params->op) : "Field maths";
    };
    def.followWires = [](const Graph& graph, Node& node) {
        auto* params = std::get_if<FieldMathParams>(&node.params);
        if (params == nullptr)
            return; // wrong settings: ValidateGraph reports it
        params->wiredFields = 0;
        for (const auto& wire : graph.wires)
        {
            if (wire.toNode == node.id && wire.param.empty() && wire.toInput >= 0 && wire.toInput < FieldInputCount(params->op))
                params->wiredFields |= 1 << wire.toInput;
        }
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        if (!KnownOp(ParamsOf<FieldMathParams>(node).op))
            errors.push_back({node.id, Label(node) + ": it doesn't know this operation."});
        CheckParamRanges(ParamsOfOp(node), node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        object["op"] = kOpJson[static_cast<size_t>(ParamsOf<FieldMathParams>(node).op)];
        WriteParams(ParamsOfOp(node), node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        std::string op = kOpJson[0];
        ReadField(object, "op", op, path, issues);
        if (const auto* it = std::ranges::find(kOpJson, op); it != std::end(kOpJson))
            node.params = FieldMathDefaults(static_cast<FieldOp>(it - std::begin(kOpJson)));
        else
            issues.push_back(JsonError(path + "/op", "unknown operation \"" + op + "\" (expected add, subtract, multiply, mix, remap, clamp or smoothstep)"));
        ReadParams(ParamsOfOp(node), object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

// The Expression node: a formula of x, y, z and its three field inputs a, b, c, written as text
// ("sin(x * a) + b * y"). It is compiled to the same shader steps the Field maths nodes make
// (field/FieldExpression.hpp, field/FieldCompiler.cpp), so it is only a shorter way to write a patch.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

constexpr size_t kLongestFormula = 400;

template<float ExpressionParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<ExpressionParams>(node).*Member; };
template<float ExpressionParams::* Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) {
    ParamsOf<ExpressionParams>(node).*Member = value;
};
/// Shown while field input `Input` has no wire: its number is what the field is there.
template<int Input>
constexpr auto Unwired = [](const Node& node) {
    return (ParamsOf<ExpressionParams>(node).wiredFields & (1 << Input)) == 0;
};

/// The number field input `Input` is everywhere while nothing is wired into it.
template<float ExpressionParams::* Member, int Input>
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
            .undo = "Change Expression Input",
            .visible = Unwired<Input>,
            .passThrough = true};
}

constexpr ParamDef kParams[] = {
    Number<&ExpressionParams::a, 0>("a", "a", "a %.2f"),
    Number<&ExpressionParams::b, 1>("b", "b", "b %.2f"),
    Number<&ExpressionParams::c, 2>("c", "c", "c %.2f"),
};

auto OutputField(const Node&) -> std::optional<PortKind>
{
    return PortKind::Field;
}

auto InputField(const Node&, int) -> PortKind
{
    return PortKind::Field;
}

/// Marks which field inputs have a wire in (ExpressionParams::wiredFields), so their numbers hide.
void MarkWiredFields(const Graph& graph, Node& node)
{
    auto* params = std::get_if<ExpressionParams>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    params->wiredFields = 0;
    for (const auto& wire : graph.wires)
    {
        const bool intoThisNode = wire.toNode == node.id && wire.param.empty();
        const bool intoAField = wire.toInput >= 0 && wire.toInput < 3;
        if (intoThisNode && intoAField)
            params->wiredFields |= 1 << wire.toInput;
    }
}

void CheckFormulaAndRanges(const Node& node, std::vector<GraphError>& errors)
{
    CheckParamRanges(kParams, node, errors);

    if (ParamsOf<ExpressionParams>(node).formula.size() > kLongestFormula)
        errors.push_back({node.id, Label(node) + ": the formula is too long."});
}

void WriteFormulaAndParams(const Node& node, nlohmann::json& object)
{
    object["formula"] = ParamsOf<ExpressionParams>(node).formula;
    WriteParams(kParams, node, object);
}

void ReadFormulaAndParams(const nlohmann::json& object,
                          Node& node,
                          const std::string& path,
                          std::vector<Issue>& issues)
{
    ReadField(object, "formula", ParamsOf<ExpressionParams>(node).formula, path, issues);
    ReadParams(kParams, object, node, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "A field to use as a in the formula.",
    "A field to use as b in the formula.",
    "A field to use as c in the formula.",
};

constexpr NodeHelp kHelp{
    .what = "Makes a field from a formula you type.",
    .next = "Type sin(x * 10) and wire it into Draw field to see stripes.",
    .inputs = kInputHelp,
    .outputs = kFieldOutputHelp,
};

/// A field worked out at each point from a formula: x, y, z, the three fields wired in (a, b, c),
/// numbers, + - * / ^, and functions like sin, abs, min and mix.
auto ExpressionDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Expression;
    def.jsonName = "expression";
    def.idPrefix = "expression";
    def.displayName = "Expression";
    def.help = kHelp;
    def.defaults = ExpressionParams{};

    def.output = OutputField;
    def.inputCount = [](const Node&) { return 3; };
    def.inputKind = InputField;
    def.params = kParams;
    def.followWires = MarkWiredFields;

    def.checkParams = CheckFormulaAndRanges;
    def.write = WriteFormulaAndParams;
    def.read = ReadFormulaAndParams;
    return def;
}

} // namespace gv::model::nodes

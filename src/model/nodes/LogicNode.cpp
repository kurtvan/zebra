#include "model/nodes/LogicNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <span>

namespace gv::model {

namespace {

constexpr const char* kOpNames[] = {"AND", "OR", "NOT", "Toggle", "Counter"};      // by LogicOp
constexpr const char* kOpJson[] = {"and", "or", "not", "toggle", "counter"};       // by LogicOp

auto Grows(LogicOp op) -> bool
{
    return op == LogicOp::And || op == LogicOp::Or;
}

auto On(float value) -> bool
{
    return value >= 0.5f;
}

/// What an input of `op` is while it's empty: on for And, off for the others, so it changes nothing.
auto Identity(LogicOp op) -> float
{
    return op == LogicOp::And ? 1.0f : 0.0f;
}

/// Input "a" is values[0], "b" values[1]... Other params (Counter's count): -1.
auto InputIndex(std::string_view name) -> int
{
    return name.size() == 1 && name[0] >= 'a' && name[0] < 'a' + kMaxLogicInputs ? name[0] - 'a' : -1;
}

auto GetInput(const Node& node, const ParamDef& def) -> float
{
    const auto& params = ParamsOf<LogicParams>(node);
    const auto index = static_cast<size_t>(InputIndex(def.name));
    return index < params.values.size() ? params.values[index] : Identity(params.op);
}

void SetInput(Node& node, const ParamDef& def, float value)
{
    auto& params = ParamsOf<LogicParams>(node);
    const auto index = static_cast<size_t>(InputIndex(def.name));
    if (index >= params.values.size())
        params.values.resize(index + 1, Identity(params.op));
    params.values[index] = value;
}

/// An on/off input: a checkbox while unwired; wired, on from 0.5 (Modulate).
constexpr auto Input(const char* name, const char* label) -> ParamDef
{
    return {.name = name,
            .label = label,
            .get = GetInput,
            .set = SetInput,
            .tooltip = "Wire something that turns on and off in here, like a Threshold. With "
                       "nothing wired in, the checkbox is used.",
            .undo = "Turn On Logic Input",
            .kind = ParamKind::Checkbox,
            .undoOff = "Turn Off Logic Input"};
}

constexpr ParamDef kLettered[] = {
    Input("a", "a"), Input("b", "b"), Input("c", "c"), Input("d", "d"),
    Input("e", "e"), Input("f", "f"), Input("g", "g"), Input("h", "h"),
};
static_assert(std::size(kLettered) == kMaxLogicInputs);

constexpr ParamDef kNot[] = {Input("a", "Input")};

constexpr ParamDef kToggle[] = {
    {.name = "a",
     .label = "Input",
     .get = GetInput,
     .set = SetInput,
     .tooltip = "Wire an on/off signal in, like a Threshold: it flips each time that turns on.",
     .kind = ParamKind::Event},
};

constexpr ParamDef kCounter[] = {
    {.name = "a",
     .label = "Input",
     .get = GetInput,
     .set = SetInput,
     .tooltip = "Wire an on/off signal in, like a Threshold: it steps each time that turns on.",
     .kind = ParamKind::Event},
    {.name = "count",
     .label = "Count",
     .low = static_cast<float>(kMinLogicCount),
     .high = static_cast<float>(kMaxLogicCount),
     .get = [](const Node& node, const ParamDef&) { return static_cast<float>(ParamsOf<LogicParams>(node).count); },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<LogicParams>(node).count = static_cast<int>(std::lround(value)); },
     .format = "count %.0f",
     .integer = true,
     .tooltip = "How many steps it counts before going back to the first. Match it to the options of the choice it steps.",
     .undo = "Change Counter Count"},
};

auto ParamsOfOp(const Node& node) -> std::span<const ParamDef>
{
    const auto* params = std::get_if<LogicParams>(&node.params);
    if (params == nullptr)
        return {};
    switch (params->op)
    {
        case LogicOp::Not: return kNot;
        case LogicOp::Toggle: return kToggle;
        case LogicOp::Counter: return kCounter;
        default: break;
    }
    return std::span(kLettered).first(std::clamp(params->values.size(), size_t{1}, std::size(kLettered)));
}

} // namespace

auto LogicOpName(LogicOp op) -> const char*
{
    return kOpNames[static_cast<size_t>(op)];
}

auto LogicInputCount(LogicOp op, int lastWired) -> int
{
    return Grows(op) ? std::clamp(lastWired + 2, 2, kMaxLogicInputs) : 1;
}

auto LogicDefaults(LogicOp op) -> LogicParams
{
    LogicParams params;
    params.op = op;
    params.values.assign(static_cast<size_t>(LogicInputCount(op, -1)), Identity(op));
    return params;
}

auto LogicOutput(const LogicParams& params, std::optional<float> last) -> float
{
    const bool input = !params.values.empty() && On(params.values[0]);
    const float lastValue = last && std::isfinite(*last) ? *last : 0.0f;
    switch (params.op)
    {
        case LogicOp::And: return std::ranges::all_of(params.values, On) ? 1.0f : 0.0f;
        case LogicOp::Or: return std::ranges::any_of(params.values, On) ? 1.0f : 0.0f;
        case LogicOp::Not: return input ? 0.0f : 1.0f;
        case LogicOp::Toggle: return On(lastValue) != input ? 1.0f : 0.0f;
        case LogicOp::Counter:
        {
            const int count = std::clamp(params.count, kMinLogicCount, kMaxLogicCount);
            const int steps = count - 1;
            int step = std::clamp(static_cast<int>(std::lround(lastValue * static_cast<float>(steps))), 0, steps);
            if (input)
                step = (step + 1) % count;
            return static_cast<float>(step) / static_cast<float>(steps);
        }
    }
    return 0.0f;
}

} // namespace gv::model

namespace gv::model::nodes {

constexpr const char* kStepOutputHelp[] = {
    "The step it's on now, from 0 to 1. Wire it into a choice or any slider.",
};

constexpr NodeHelp kHelpByOp[] = {
    {.what = "On only while all of its inputs are on.",
     .next = "Wire two Thresholds in to switch something when both happen at once.",
     .outputs = kSwitchOutputHelp},
    {.what = "On while any of its inputs is on.",
     .next = "Wire two Thresholds in to switch something when either happens.",
     .outputs = kSwitchOutputHelp},
    {.what = "On while its input is off, and off while it's on.",
     .next = "Wire a Threshold in to switch something off with loud sounds.",
     .outputs = kSwitchOutputHelp},
    {.what = "Flips each time its input turns on: on, then off, then on again.",
     .next = "Wire a Threshold in, and this into a checkbox.",
     .outputs = kSwitchOutputHelp},
    {.what = "Moves on a step each time its input turns on, and starts over after the last.",
     .next = "Wire a Threshold in, and this into a choice, to step through its options.",
     .outputs = kStepOutputHelp},
};

auto HelpOfOp(const Node& node) -> NodeHelp
{
    return kHelpByOp[static_cast<size_t>(ParamsOf<LogicParams>(node).op)];
}

/// On/off logic: AND, OR and NOT of on/off inputs (wired ones on from 0.5), a Toggle that flips and a Counter
/// that steps on each rise of its input. Toggle and Counter remember their output from frame to frame
/// (SignalInputs::previous), which the engine keeps per scene.
auto LogicDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Logic;
    def.jsonName = "logic";
    def.idPrefix = "logic";
    def.displayName = "Logic";
    def.helpFor = HelpOfOp;
    def.defaults = LogicParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.paramsFor = ParamsOfOp;
    def.label = [](const Node& node) -> std::string {
        const auto* params = std::get_if<LogicParams>(&node.params);
        return params != nullptr ? LogicOpName(params->op) : "Logic";
    };
    def.followWires = [](const Graph& graph, Node& node) {
        auto* params = std::get_if<LogicParams>(&node.params);
        if (params == nullptr)
            return; // wrong settings: ValidateGraph reports it
        int last = -1;
        for (const auto& wire : graph.wires)
        {
            if (wire.toNode == node.id)
                last = std::max(last, InputIndex(wire.param));
        }
        params->values.resize(static_cast<size_t>(LogicInputCount(params->op, last)), Identity(params->op));
    };
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const auto& params = ParamsOf<LogicParams>(node);
        if (params.values.size() != static_cast<size_t>(LogicInputCount(params.op, static_cast<int>(params.values.size()) - 2)))
            errors.push_back({node.id, Label(node) + ": it has the wrong number of inputs."});
        if (std::ranges::any_of(params.values, [](float value) { return value != 0.0f && value != 1.0f; }))
            errors.push_back({node.id, Label(node) + ": each input must be on or off."});
        CheckRange(errors, node, "the count", params.count, kMinLogicCount, kMaxLogicCount, "2 and 32");
    };
    def.signal = [](const Node& node, const SignalInputs& inputs) {
        const auto it = inputs.previous.find(node.id);
        return LogicOutput(ParamsOf<LogicParams>(node), it != inputs.previous.end() ? std::optional(it->second) : std::nullopt);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<LogicParams>(node);
        object["op"] = kOpJson[static_cast<size_t>(params.op)];
        object["values"] = params.values;
        if (params.op == LogicOp::Counter)
            object["count"] = params.count;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        std::string op = kOpJson[0];
        ReadField(object, "op", op, path, issues);
        auto& params = ParamsOf<LogicParams>(node);
        if (const auto* it = std::ranges::find(kOpJson, op); it != std::end(kOpJson))
            params = LogicDefaults(static_cast<LogicOp>(it - std::begin(kOpJson)));
        else
            issues.push_back(JsonError(path + "/op", "unknown operation \"" + op + "\" (expected and, or, not, toggle or counter)"));
        ReadField(object, "values", params.values, path, issues);
        ReadField(object, "count", params.count, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

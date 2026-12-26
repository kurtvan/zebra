// The Math node: one number worked out from others (sum, difference, product, quotient, log curve,
// absolute value or sine). Its canvas UI is app/nodes/MathNode.cpp; the web player's copy is
// web/src/nodes/math.ts.

#include "model/nodes/MathNode.hpp"
#include "model/nodes/LfoNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <limits>
#include <span>

namespace gv::model {

namespace {

// Both by MathOp.
constexpr const char* kOpNames[] = {"Sum", "Difference", "Multiply", "Divide",
                                    "Log", "Absolute",   "Sine"};
constexpr const char* kOpJson[] = {"sum", "difference", "multiply", "divide",
                                   "log", "absolute",   "sine"};
constexpr float kInputLimit = 10.0f; //!< An unwired input's number: -10..10.
constexpr float kMostTurns = 16.0f;

auto Grows(MathOp op) -> bool
{
    return op == MathOp::Sum || op == MathOp::Multiply;
}

/// The value of input `index`, or the identity if the node has no such input.
auto ValueAt(const MathParams& params, size_t index) -> float
{
    return index < params.values.size() ? params.values[index] : MathIdentity(params.op);
}

/// Input "a" is values[0], "b" values[1]... Other params (Log's curve): -1.
auto InputIndex(std::string_view name) -> int
{
    return name.size() == 1 && name[0] >= 'a' && name[0] < 'a' + kMaxMathInputs ? name[0] - 'a' : -1;
}

constexpr auto Input(const char* name, const char* label, const char* format) -> ParamDef
{
    return {.name = name,
            .label = label,
            .low = -kInputLimit,
            .high = kInputLimit,
            .get = [](const Node& node, const ParamDef& def) { return ValueAt(ParamsOf<MathParams>(node), static_cast<size_t>(InputIndex(def.name))); },
            .set =
                [](Node& node, const ParamDef& def, float value) {
                    auto& values = ParamsOf<MathParams>(node).values;
                    const auto index = static_cast<size_t>(InputIndex(def.name));
                    if (index >= values.size())
                        values.resize(index + 1, MathIdentity(ParamsOf<MathParams>(node).op));
                    values[index] = value;
                },
            .format = format,
            .tooltip = "Wire a number in, or set one here to use while nothing is wired.",
            .undo = "Change Math Input",
            .passThrough = true};
}

constexpr ParamDef kLettered[] = {
    Input("a", "a", "a %.2f"), Input("b", "b", "b %.2f"), Input("c", "c", "c %.2f"), Input("d", "d", "d %.2f"),
    Input("e", "e", "e %.2f"), Input("f", "f", "f %.2f"), Input("g", "g", "g %.2f"), Input("h", "h", "h %.2f"),
};
static_assert(std::size(kLettered) == kMaxMathInputs);

constexpr ParamDef kLog[] = {
    Input("a", "Input", "in %.2f"),
    {.name = "curve",
     .label = "Curve",
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<MathParams>(node).curve; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<MathParams>(node).curve = value; },
     .format = "curve %.2f",
     .tooltip = "How strongly the curve bends: 0 is a straight line, 1 lifts the low end most and softens the top.",
     .undo = "Change Log Curve"},
};

constexpr ParamDef kSine[] = {
    Input("a", "Input", "in %.2f"),
    {.name = "turns",
     .label = "Turns",
     .low = 0.0f,
     .high = kMostTurns,
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<MathParams>(node).turns; },
     .set =
         [](Node& node, const ParamDef&, float value) { ParamsOf<MathParams>(node).turns = value; },
     .format = "turns %.2f",
     .tooltip = "How many times round for each 1 that comes in. With a whole number, a Saw LFO's "
                "loop joins up with no jump.",
     .undo = "Change Sine Turns"},
    {.name = "phase",
     .label = "Phase",
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<MathParams>(node).phase; },
     .set =
         [](Node& node, const ParamDef&, float value) { ParamsOf<MathParams>(node).phase = value; },
     .format = "phase %.2f",
     .tooltip = "Where in the turn it starts. 0.25 makes it a cosine: it starts at the top.",
     .undo = "Change Sine Phase"},
};

/// The settings and inputs a node shows, which depend on its operation.
auto ParamsOfOp(const Node& node) -> std::span<const ParamDef>
{
    const auto* params = std::get_if<MathParams>(&node.params);

    if (params == nullptr)
        return {};

    switch (params->op)
    {
        case MathOp::Log: return kLog;
        case MathOp::Absolute: return std::span(kLog).first(1);
        case MathOp::Sine:
            return kSine;
        default: break;
    }

    const size_t count = std::clamp(params->values.size(), size_t{1}, std::size(kLettered));
    return std::span(kLettered).first(count);
}

/// `value` as a float, if it is a finite one.
auto Finite(double value) -> std::optional<float>
{
    if (!std::isfinite(value) || std::abs(value) > static_cast<double>(std::numeric_limits<float>::max()))
        return std::nullopt;
    return static_cast<float>(value);
}

} // namespace

auto MathOpName(MathOp op) -> const char*
{
    return kOpNames[static_cast<size_t>(op)];
}

auto MathIdentity(MathOp op) -> float
{
    return op == MathOp::Multiply || op == MathOp::Divide ? 1.0f : 0.0f;
}

auto MathInputCount(MathOp op, int lastWired) -> int
{
    if (Grows(op))
        return std::clamp(lastWired + 2, 2, kMaxMathInputs);
    return op == MathOp::Difference || op == MathOp::Divide ? 2 : 1;
}

auto MathDefaults(MathOp op) -> MathParams
{
    MathParams params;
    params.op = op;
    params.values.assign(static_cast<size_t>(MathInputCount(op, -1)), MathIdentity(op));
    return params;
}

auto LogCurve(float x, float curve) -> float
{
    const double clamped = std::clamp(static_cast<double>(x), 0.0, 1.0);
    // log(1 + k x) / log(1 + k): k = 0 is the straight line, k = 999 bends hard (x = 0.1 is already 0.67).
    const double k = std::pow(1000.0, std::clamp(static_cast<double>(curve), 0.0, 1.0)) - 1.0;
    if (k < 1e-6)
        return static_cast<float>(clamped);
    return static_cast<float>(std::log1p(k * clamped) / std::log1p(k));
}

namespace {

/// Why `params` has no answer, in plain words; nullptr when it has one.
auto ReasonToHold(const MathParams& params) -> const char*
{
    const bool notANumber =
        std::ranges::any_of(params.values, [](float value) { return !std::isfinite(value); });

    if (notANumber)
        return "An input isn't a number: holding the last value.";

    if (params.op == MathOp::Divide && ValueAt(params, 1) == 0.0f)
        return "Dividing by zero: holding the last value.";

    if (params.op == MathOp::Log && ValueAt(params, 0) < 0.0f)
        return "Below zero: holding the last value.";

    return nullptr;
}

auto SumOfValues(const MathParams& params) -> double
{
    double sum = 0.0;

    for (float value : params.values)
        sum += value;

    return sum;
}

auto ProductOfValues(const MathParams& params) -> double
{
    double product = 1.0;

    for (float value : params.values)
        product *= value;

    return product;
}

/// A Sine LFO's wave at `a` turns times Turns, so a Saw LFO into it moves just like a Sine LFO.
auto SineOfTurns(const MathParams& params) -> float
{
    const LfoParams wave{.shape = LfoShape::Sine, .phase = params.phase};
    const double turned = static_cast<double>(ValueAt(params, 0)) * params.turns;
    return LfoValueAt(wave, turned);
}

/// The operation worked out on inputs ReasonToHold has passed. It can be too big for a float.
auto ComputeOperation(const MathParams& params) -> double
{
    const double a = ValueAt(params, 0);
    const double b = ValueAt(params, 1);

    switch (params.op)
    {
        case MathOp::Sum:
            return SumOfValues(params);
        case MathOp::Difference:
            return a - b;
        case MathOp::Multiply:
            return ProductOfValues(params);
        case MathOp::Divide:
            return a / b;
        case MathOp::Log:
            return LogCurve(static_cast<float>(a), params.curve);
        case MathOp::Absolute:
            return std::abs(a);
        case MathOp::Sine:
            return SineOfTurns(params);
    }

    return 0.0;
}

} // namespace

auto MathAnswerOf(const MathParams& params) -> MathAnswer
{
    const char* reason = ReasonToHold(params);

    if (reason != nullptr)
        return {std::nullopt, reason};

    const std::optional<float> value = Finite(ComputeOperation(params));

    if (!value)
        return {std::nullopt, "The answer is too big: holding the last value."};

    return {value, nullptr};
}

} // namespace gv::model

namespace gv::model::nodes {

constexpr const char* kOutputHelp[] = {
    "The answer now. Wire it into any slider, or into more maths.",
};

constexpr NodeHelp kHelpByOp[] = {
    {.what = "Adds numbers together.",
     .next = "Wire an LFO and an Envelope in to move one slider with both.",
     .outputs = kOutputHelp},
    {.what = "Takes b away from a.",
     .next = "Wire an LFO into b, with a at 1, to turn its movement upside down.",
     .outputs = kOutputHelp},
    {.what = "Multiplies numbers together. By 0.3 a movement gets smaller, by 2 it gets bigger.",
     .next = "Wire an LFO into a, and set b.",
     .outputs = kOutputHelp},
    {.what = "Divides a by b. When b is 0 it keeps its last answer.",
     .next = "Wire a number into a, and set b to 2 to halve it.",
     .outputs = kOutputHelp},
    {.what = "Bends a number from 0 to 1 so the low end counts for more.",
     .next = "Wire an Envelope in to bring out quiet sounds.",
     .outputs = kOutputHelp},
    {.what = "Turns a number below 0 into the same number above it: -2 becomes 2.",
     .next = "Wire a Difference in to get how far apart two numbers are.",
     .outputs = kOutputHelp},
    {.what = "A smooth wave from 0 to 1. Its input counts turns: 0 to 1 is once round.",
     .next = "Wire a Saw LFO in. Two, with different Turns, draw a looping curve.",
     .outputs = kOutputHelp},
};

namespace {

auto HelpForMath(const Node& node) -> NodeHelp
{
    return kHelpByOp[static_cast<size_t>(ParamsOf<MathParams>(node).op)];
}

auto LabelMath(const Node& node) -> std::string
{
    const auto* params = std::get_if<MathParams>(&node.params);
    return params != nullptr ? MathOpName(params->op) : "Math";
}

/// Grows or shrinks a Sum's or Multiply's inputs to fit the wires into it.
void FitInputsToWires(const Graph& graph, Node& node)
{
    auto* params = std::get_if<MathParams>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    int last = -1;

    for (const auto& wire : graph.wires)
    {
        if (wire.toNode == node.id)
            last = std::max(last, InputIndex(wire.param));
    }

    const auto count = static_cast<size_t>(MathInputCount(params->op, last));
    params->values.resize(count, MathIdentity(params->op));
}

void CheckMathParams(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<MathParams>(node);
    const int lastShown = static_cast<int>(params.values.size()) - 2;
    const auto expected = static_cast<size_t>(MathInputCount(params.op, lastShown));

    if (params.values.size() != expected)
        errors.push_back({node.id, Label(node) + ": it has the wrong number of inputs."});

    for (float value : params.values)
        CheckRange(errors, node, "an input's number", value, -kInputLimit, kInputLimit,
                   "-10 and 10");

    CheckRange(errors, node, "the curve", params.curve, 0.0, 1.0, "0 and 1");
    CheckRange(errors, node, "turns", params.turns, 0.0, kMostTurns, "0 and 16");
    CheckRange(errors, node, "phase", params.phase, 0.0, 1.0, "0 and 1");
}

/// The answer, or the last one while there's none.
auto MathOutput(const Node& node, const SignalInputs& inputs) -> float
{
    const auto answer = MathAnswerOf(ParamsOf<MathParams>(node)).value;

    if (answer)
        return *answer;

    const auto last = inputs.previous.find(node.id);
    const bool hasLast = last != inputs.previous.end() && std::isfinite(last->second);
    return hasLast ? last->second : 0.0f;
}

void WriteMath(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<MathParams>(node);
    object["op"] = kOpJson[static_cast<size_t>(params.op)];
    object["values"] = params.values;

    if (params.op == MathOp::Log)
        object["curve"] = params.curve;

    if (params.op == MathOp::Sine)
    {
        object["turns"] = params.turns;
        object["phase"] = params.phase;
    }
}

/// Sets `params` to a new node of the operation the file names, or reports a name not known.
void ReadOperation(const nlohmann::json& object,
                   MathParams& params,
                   const std::string& path,
                   std::vector<Issue>& issues)
{
    std::string name = kOpJson[0];
    ReadField(object, "op", name, path, issues);
    const auto* found = std::ranges::find(kOpJson, name);

    if (found == std::end(kOpJson))
    {
        issues.push_back(
            JsonError(path + "/op", "unknown operation \"" + name +
                                        "\" (expected sum, difference, multiply, divide, log, "
                                        "absolute or sine)"));
        return;
    }

    params = MathDefaults(static_cast<MathOp>(found - std::begin(kOpJson)));
}

void ReadMath(const nlohmann::json& object,
              Node& node,
              const std::string& path,
              std::vector<Issue>& issues)
{
    auto& params = ParamsOf<MathParams>(node);
    ReadOperation(object, params, path, issues);
    ReadField(object, "values", params.values, path, issues);
    ReadField(object, "curve", params.curve, path, issues);
    ReadField(object, "turns", params.turns, path, issues);
    ReadField(object, "phase", params.phase, path, issues);
}

} // namespace

/// A number worked out from the numbers wired into it (or set on its inputs): their sum,
/// difference, product or quotient, or a log curve, absolute value or sine of one. Its answer isn't
/// clamped; the setting it moves clamps it. While there's no answer (dividing by zero), it holds
/// its last.
auto MathDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Math;
    def.jsonName = "math";
    def.idPrefix = "math";
    def.displayName = "Math";
    def.helpFor = HelpForMath;
    def.defaults = MathParams{};

    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.paramsFor = ParamsOfOp;
    def.label = LabelMath;
    def.followWires = FitInputsToWires;
    def.signal = MathOutput;

    def.checkParams = CheckMathParams;
    def.write = WriteMath;
    def.read = ReadMath;
    return def;
}

} // namespace gv::model::nodes

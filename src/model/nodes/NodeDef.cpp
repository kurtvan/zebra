#include "model/nodes/NodeDef.hpp"
#include "model/Groups.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>

#include <array>
#include <cctype>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <set>
#include <string>
#include <utility>

namespace gv::model {

namespace {

auto BuildDefs() -> std::array<NodeDef, kNodeTypeCount>
{
    std::array<NodeDef, kNodeTypeCount> defs = {
        nodes::VideoSourceDef(), nodes::ContrastDef(),    nodes::SaturationDef(),
        nodes::LumaGateDef(),    nodes::OpacityDef(),     nodes::MilkdropPresetDef(),
        nodes::SwitcherDef(),    nodes::ViewportDef(),    nodes::IsfShaderDef(),
        nodes::LfoDef(),         nodes::AudioInDef(),     nodes::EnvelopeDef(),
        nodes::BandDef(),        nodes::MathDef(),        nodes::ThresholdDef(),
        nodes::LogicDef(),       nodes::BoxDef(),         nodes::LightDef(),
        nodes::CameraDef(),      nodes::PositionDef(),    nodes::ConstantDef(),
        nodes::FieldMathDef(),   nodes::NoiseDef(),       nodes::DrawFieldDef(),
        nodes::OctavesDef(),     nodes::RaymarchDef(),    nodes::FieldSpaceDef(),
        nodes::ExpressionDef(),  nodes::GroupDef(),       nodes::ImageDef(),
        nodes::BeatDef(),        nodes::InvertDef(),      nodes::ColourKeyDef(),
        nodes::BlendDef(),       nodes::SphereDef(),      nodes::PlaneDef(),
        nodes::TorusDef(),       nodes::TransformDef(),   nodes::JoinObjectsDef(),
        nodes::ParticlesDef(),   nodes::TextDef(),        nodes::MaterialDef(),
        nodes::FieldShapeDef(),  nodes::FieldGroundDef(), nodes::PlacePictureDef(),
        nodes::SmoothDef(),      nodes::SpeedDef(),       nodes::FieldDistanceDef(),
        nodes::CellsDef(),       nodes::FeedbackDef(),    nodes::PushPictureDef(),
    };
    // Def() indexes by type, so each definition must sit at its own type's index.
    for (int i = 0; i < kNodeTypeCount; ++i)
    {
        if (static_cast<int>(defs[static_cast<size_t>(i)].type) != i)
            std::abort();
    }
    return defs;
}

auto Defs() -> std::array<NodeDef, kNodeTypeCount>&
{
    static auto defs = BuildDefs();
    return defs;
}

} // namespace

auto SwapDefForTests(NodeDef def) -> NodeDef
{
    return std::exchange(Defs()[static_cast<size_t>(def.type)], std::move(def));
}

auto Def(NodeType type) -> const NodeDef&
{
    return Defs()[static_cast<size_t>(type)];
}

auto NodeDefs() -> std::span<const NodeDef>
{
    return Defs();
}

auto NodeTypeFromJson(std::string_view name) -> std::optional<NodeType>
{
    for (const auto& def : Defs())
    {
        if (name == def.jsonName || std::ranges::find(def.formerJsonNames, name) != def.formerJsonNames.end())
            return def.type;
    }
    return std::nullopt;
}

auto Label(const Node& node) -> std::string
{
    const NodeDef& def = Def(node.type);
    return def.label != nullptr ? def.label(node) : def.displayName;
}

void CheckRange(std::vector<GraphError>& errors, const Node& node, const char* what, double value, double low, double high, const char* range)
{
    if (!(value >= low && value <= high))
        errors.push_back({node.id, Label(node) + ": " + what + " must be between " + range + "."});
}

void CheckParamRanges(std::span<const ParamDef> params, const Node& node, std::vector<GraphError>& errors)
{
    for (const auto& param : params)
    {
        if (param.kind == ParamKind::Choice)
            continue; // its node checks its own
        char range[48];
        std::snprintf(range, sizeof range, "%g and %g", static_cast<double>(param.low), static_cast<double>(param.high));
        std::string what = param.label;
        what[0] = static_cast<char>(std::tolower(static_cast<unsigned char>(what[0])));
        CheckRange(errors, node, what.c_str(), param.get(node, param), param.low, param.high, range);
    }
}

auto MakesOwnPicture(const Node& node) -> bool
{
    switch (node.type)
    {
        case NodeType::Camera:
        case NodeType::DrawField:
        case NodeType::Raymarch:
        case NodeType::Image:
        case NodeType::Text:
            return true;
        default:
            return IsGenerator(node);
    }
}

auto ChainStart(const Graph& graph, const Node* node) -> const Node*
{
    for (int steps = 0; node != nullptr && steps <= static_cast<int>(graph.nodes.size()); ++steps)
    {
        const bool startsHere = !ChangesPicture(node->type) || IsGenerator(*node);

        if (startsHere)
            return node;

        node = graph.Upstream(node->id, 0);
    }
    return nullptr;
}

auto ViewportStart(const Graph& graph) -> const Node*
{
    const Node* viewport = graph.Viewport();
    return viewport != nullptr ? ChainStart(graph, graph.Upstream(viewport->id, 0)) : nullptr;
}

auto ParamsFor(const Node& node) -> std::span<const ParamDef>
{
    const NodeDef& def = Def(node.type);
    return def.paramsFor != nullptr ? def.paramsFor(node) : def.params;
}

auto ParamIndex(const Node& node, std::string_view name) -> int
{
    const auto params = ParamsFor(node);
    const auto it = std::ranges::find_if(params, [&](const ParamDef& param) { return name == param.name; });
    return it != params.end() ? static_cast<int>(it - params.begin()) : -1;
}

auto WiredParams(const Graph& graph, const Node& node) -> std::vector<std::pair<int, std::string>>
{
    std::vector<std::pair<int, std::string>> wired;
    for (int param = 0; param < static_cast<int>(ParamsFor(node).size()); ++param)
    {
        const Wire* wire = graph.WireInto(node.id, ParamInput(node, param));
        if (wire != nullptr && graph.Find(wire->fromNode) != nullptr)
            wired.emplace_back(param, SignalKey(*wire));
    }
    return wired;
}

namespace {

/// Whether `node` gives Number values: a signal of its own, and settings of its kind.
auto GivesSignals(const Node& node) -> bool
{
    const NodeDef& def = Def(node.type);
    const bool hasSignal = def.signal != nullptr || def.outputSignal != nullptr;
    return hasSignal && node.params.index() == def.defaults.index();
}

/// Every Number output of `node` this frame, from its settings moved by the values already in `values`.
void EvaluateOutputs(const Graph& graph,
                     const Node& node,
                     const SignalInputs& inputs,
                     SignalValues& values)
{
    const NodeDef& def = Def(node.type);
    const SignalValues* previous = inputs.previous.empty() ? nullptr : &inputs.previous;
    // Event params (a Toggle's input) rise against last frame's values; on the first frame, none do.
    const Node moved = ModulatedNode(node, WiredParams(graph, node), values, previous);

    if (def.outputSignal == nullptr)
    {
        values[node.id] = def.signal(moved, inputs);
        return;
    }

    const auto outputs = Outputs(node);
    for (int output = 0; output < static_cast<int>(outputs.size()); ++output)
    {
        if (outputs[static_cast<size_t>(output)].kind == PortKind::Number)
            values[SignalKey(node.id, output)] = def.outputSignal(moved, inputs, output);
    }
}

} // namespace

auto EvaluateSignals(const Graph& graph, const SignalInputs& inputs) -> SignalValues
{
    if (HasGroups(graph))
        return EvaluateGroupedSignals(graph, inputs);

    SignalValues values;
    std::set<std::string> started; // evaluated or being evaluated: a loop (ValidateGraph refuses those) stops here

    std::function<void(const Node&)> evaluate = [&](const Node& node) {
        if (!GivesSignals(node) || !started.insert(node.id).second)
            return;

        // The Number nodes moving this one's settings go first.
        for (const Wire& wire : graph.wires)
        {
            const Node* upstream = wire.toNode == node.id ? graph.Find(wire.fromNode) : nullptr;
            if (upstream != nullptr)
                evaluate(*upstream);
        }

        EvaluateOutputs(graph, node, inputs, values);
    };

    for (const auto& node : graph.nodes)
        evaluate(node);
    return values;
}

auto DepthOf(const Node& node, int param) -> float
{
    const auto it = node.depths.find(ParamsFor(node)[static_cast<size_t>(param)].name);
    return it != node.depths.end() ? it->second : 1.0f;
}

auto Modulate(const Node& node, int param, float signal) -> float
{
    const ParamDef& def = ParamsFor(node)[static_cast<size_t>(param)];
    if (def.passThrough)
        return signal;
    if (def.kind == ParamKind::Checkbox) // the signal outright, whatever the set value and depth
        return signal >= 0.5f ? def.high : def.low;
    if (def.kind == ParamKind::Choice)
        return def.low + std::round(std::clamp(std::isnan(signal) ? 0.0f : signal, 0.0f, 1.0f) * (def.high - def.low));
    const float slider = def.get(node, def);
    const float move = (signal - 0.5f) * DepthOf(node, param);
    if (def.logarithmic && move != 0.0f) // no move keeps a value below the track's floor as it is
        return ValueAtPosition(def, SliderPosition(def, slider, slider) + move, slider);
    const float value = slider + move * (def.high - def.low);
    return std::clamp(value, def.low, def.high);
}

namespace {

/// The decimals ImGui reads from a slider's printf format (ImParseFormatPrecision): "attack %.3f s" 3, "%.0f"
/// 0, none given `fallback`, and -1 for "%e" or a "%g" with none given.
auto FormatDecimals(const char* format, int fallback) -> int
{
    const char* at = format;
    while ((at = std::strchr(at, '%')) != nullptr && at[1] == '%') // "%%" is a literal %
        at += 2;
    if (at == nullptr)
        return fallback;
    ++at;
    while (std::isdigit(static_cast<unsigned char>(*at)) != 0)
        ++at;
    constexpr int kNone = -2;
    int decimals = kNone;
    if (*at == '.')
    {
        char* end = nullptr;
        const long parsed = std::strtol(at + 1, &end, 10);
        decimals = parsed >= 0 && parsed <= 99 ? static_cast<int>(parsed) : fallback;
        at = end;
    }
    if (*at == 'e' || *at == 'E' || ((*at == 'g' || *at == 'G') && decimals == kNone))
        return -1;
    return decimals == kNone ? fallback : decimals;
}

} // namespace

auto SliderFloor(const ParamDef& def, float shown) -> double
{
    const char* format = def.formatFor != nullptr ? def.formatFor(shown) : def.format;
    const double step = std::pow(0.1, FormatDecimals(format, 3));
    return std::abs(def.low) < step ? step : def.low;
}

auto SliderPosition(const ParamDef& def, float value, float shown) -> float
{
    if (!def.logarithmic)
        return std::clamp((value - def.low) / (def.high - def.low), 0.0f, 1.0f);
    const double floor = SliderFloor(def, shown);
    if (value <= floor)
        return 0.0f;
    if (value >= def.high)
        return 1.0f;
    return static_cast<float>(std::log(value / floor) / std::log(def.high / floor));
}

auto ValueAtPosition(const ParamDef& def, float position, float shown) -> float
{
    if (position <= 0.0f)
        return def.low;
    if (position >= 1.0f)
        return def.high;
    if (!def.logarithmic)
        return def.low + position * (def.high - def.low);
    const double floor = SliderFloor(def, shown);
    return static_cast<float>(floor * std::pow(def.high / floor, static_cast<double>(position)));
}

auto Rose(float before, float now) -> bool
{
    return before < 0.5f && now >= 0.5f;
}

auto ModulatedNode(const Node& node, std::span<const std::pair<int, std::string>> wired, const SignalValues& signals,
                   const SignalValues* previous) -> Node
{
    Node modulated = node;
    const auto params = ParamsFor(node);
    for (const auto& [param, from] : wired)
    {
        // A plan made just before its shader file changed may name a param the file no longer has.
        if (const auto it = signals.find(from); it != signals.end() && param < static_cast<int>(params.size()))
        {
            const ParamDef& def = params[static_cast<size_t>(param)];
            if (def.kind == ParamKind::Event)
            {
                bool rose = false;
                if (previous != nullptr)
                {
                    const auto before = previous->find(from);
                    rose = Rose(before != previous->end() ? before->second : 0.0f, it->second);
                }
                def.set(modulated, def, rose ? 1.0f : 0.0f);
            }
            else
                def.set(modulated, def, Modulate(node, param, it->second));
        }
    }
    return modulated;
}

auto ModulatedNode(const Graph& graph, const Node& node, const SignalValues& signals) -> Node
{
    return ModulatedNode(node, WiredParams(graph, node), signals);
}

namespace nodes {

auto EffectBase(NodeType type, const char* jsonName, const char* idPrefix, const char* displayName, NodeParams defaults) -> NodeDef
{
    NodeDef def;
    def.type = type;
    def.jsonName = jsonName;
    def.idPrefix = idPrefix;
    def.displayName = displayName;
    def.defaults = std::move(defaults);
    def.effect = true;
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Picture; };
    return def;
}

} // namespace nodes

} // namespace gv::model

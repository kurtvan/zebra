// The LFO node: a number that rises and falls in a loop, timed by a Beat's tempo wired in, the
// MIDI clock or seconds. Its wave and position are shared with the canvas (LfoNode.hpp).

#include "model/nodes/LfoNode.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::model::nodes {

namespace {

constexpr const char* kShapeNames[] = {"sine", "triangle", "saw", "square"};

/// The LFO's value at `x` (0..1) into its cycle.
auto Shape(LfoShape shape, double x) -> float
{
    switch (shape)
    {
        case LfoShape::Sine: return static_cast<float>(0.5 + 0.5 * std::sin(2.0 * std::numbers::pi * x));
        case LfoShape::Triangle: return static_cast<float>(x < 0.5 ? 2.0 * x : 2.0 - 2.0 * x);
        case LfoShape::Saw: return static_cast<float>(x);
        case LfoShape::Square: return x < 0.5 ? 1.0f : 0.0f;
    }
    return 0.0f;
}

/// A ParamDef's get and set for one of the numbers a Beat wires into the LFO.
template<float LfoParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<LfoParams>(node).*Member; };
template<float LfoParams::* Member>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<LfoParams>(node).*Member = value; };

auto GetPeriod(const Node& node, const ParamDef&) -> float
{
    return static_cast<float>(ParamsOf<LfoParams>(node).periodSeconds);
}

void SetPeriod(Node& node, const ParamDef&, float value)
{
    ParamsOf<LfoParams>(node).periodSeconds = ParamToDouble(value);
}

constexpr ParamDef kParams[] = {
    {.name = "phase",
     .label = "Phase",
     .get = Get<&LfoParams::phase>,
     .set = Set<&LfoParams::phase>,
     .format = "phase %.2f",
     .tooltip = "Where in its cycle it starts. With two Sine LFOs, one at 0 and one at 0.5, "
                "one rises as the other falls.",
     .undo = "Change LFO Phase"},
    {.name = "periodSeconds",
     .label = "Cycle without a clock",
     .low = 0.1f,
     .high = 60.0f,
     .get = GetPeriod,
     .set = SetPeriod,
     .format = "no clock: %.1f s",
     .logarithmic = true,
     .tooltip = "How long one cycle takes when no MIDI clock is running and nothing is wired "
                "into Tempo.",
     .undo = "Change LFO Period"},
    // Only a wire gives these a number (the canvas draws no slider for them), and it isn't saved.
    {.name = "tempo",
     .label = "Tempo",
     .get = Get<&LfoParams::tempo>,
     .set = Set<&LfoParams::tempo>,
     .tooltip = "Wire a Beat's Tempo in to keep time with the music. It's used even while a "
                "MIDI clock runs.",
     .undo = "Change LFO Tempo",
     .passThrough = true},
    {.name = "beatPhase",
     .label = "Beat phase",
     .get = Get<&LfoParams::beatPhase>,
     .set = Set<&LfoParams::beatPhase>,
     .tooltip = "Wire the same Beat's Phase in, as well as its Tempo, so each cycle starts "
                "right on a beat.",
     .undo = "Change LFO Beat Phase",
     .passThrough = true},
};

constexpr int kTempoParam = 2;
constexpr int kBeatPhaseParam = 3;

/// Marks which of Tempo and Beat phase have a wire in (LfoParams::wiredInputs).
void MarkWiredInputs(const Graph& graph, Node& node)
{
    auto* params = std::get_if<LfoParams>(&node.params);

    if (params == nullptr)
        return; // wrong settings: ValidateGraph reports it

    params->wiredInputs = 0;
    for (const auto& wire : graph.wires)
    {
        if (wire.toNode != node.id)
            continue;

        if (wire.param == kParams[kTempoParam].name)
            params->wiredInputs |= kLfoTempoWired;
        if (wire.param == kParams[kBeatPhaseParam].name)
            params->wiredInputs |= kLfoBeatPhaseWired;
    }
}

void CheckLfoParams(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<LfoParams>(node);
    const bool beatsOffered = std::ranges::find(kLfoBeats, params.beats) != std::end(kLfoBeats);

    if (!beatsOffered)
        errors.push_back({node.id, Label(node) + ": a cycle is 1/4, 1/2, 1, 2, 4 or 8 beats."});

    CheckRange(errors, node, "phase", params.phase, 0.0, 1.0, "0 and 1");
    CheckRange(errors, node, "the cycle without a clock", params.periodSeconds, 0.1, 60.0,
               "0.1 and 60 seconds");
}

auto LfoOutput(const Node& node, const SignalInputs& inputs) -> float
{
    return LfoValueAt(ParamsOf<LfoParams>(node), LfoPosition(node, inputs));
}

/// Writes the LFO's settings. The numbers wired in aren't settings: an LFO saves the same with
/// or without a Beat.
void WriteLfo(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<LfoParams>(node);
    object["shape"] = kShapeNames[static_cast<size_t>(params.shape)];
    object["beats"] = params.beats;
    object["phase"] = params.phase;
    object["periodSeconds"] = params.periodSeconds;
}

void ReadShape(const nlohmann::json& object,
               LfoShape& shape,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kShapeNames[0];
    ReadField(object, "shape", name, path, issues);
    const auto* found = std::ranges::find(kShapeNames, name);

    if (found == std::end(kShapeNames))
    {
        issues.push_back(
            JsonError(path + "/shape",
                      "unknown shape \"" + name + "\" (expected sine, triangle, saw or square)"));
        return;
    }

    shape = static_cast<LfoShape>(found - std::begin(kShapeNames));
}

void ReadLfo(const nlohmann::json& object,
             Node& node,
             const std::string& path,
             std::vector<Issue>& issues)
{
    auto& params = ParamsOf<LfoParams>(node);
    ReadShape(object, params.shape, path, issues);
    ReadField(object, "beats", params.beats, path, issues);
    ReadField(object, "phase", params.phase, path, issues);
    ReadField(object, "periodSeconds", params.periodSeconds, path, issues);
}

} // namespace

} // namespace gv::model::nodes

namespace gv::model {

auto LfoFollowsTempo(const LfoParams& params) -> bool
{
    return (params.wiredInputs & kLfoTempoWired) != 0;
}

auto LfoFollowsBeatPhase(const LfoParams& params) -> bool
{
    return LfoFollowsTempo(params) && (params.wiredInputs & kLfoBeatPhaseWired) != 0;
}

auto LfoBeatsOnPhase(double counted, double phase) -> double
{
    return std::round(counted - phase) + phase;
}

namespace {

/// The beats the LFO `node`, following a tempo, has run through: as counted
/// (engine/LfoBeatCounter), on this frame's Beat phase if one is wired in.
auto TempoBeats(const Node& node, const SignalInputs& inputs) -> double
{
    const auto& params = ParamsOf<LfoParams>(node);
    const auto counted = inputs.levels.find(SignalKey(node.id, kLfoCountedBeatsLevel));
    const double beats = counted != inputs.levels.end() ? counted->second : 0.0;

    if (!LfoFollowsBeatPhase(params))
        return beats;

    return LfoBeatsOnPhase(beats, params.beatPhase);
}

/// How many cycles the LFO `node` has run: in beats of the tempo wired in, else of the MIDI
/// clock, else in seconds of its own period.
auto CyclesSoFar(const Node& node, const SignalInputs& inputs) -> double
{
    const auto& params = ParamsOf<LfoParams>(node);

    if (LfoFollowsTempo(params))
        return TempoBeats(node, inputs) / params.beats;

    if (inputs.beats)
        return *inputs.beats / params.beats;

    return inputs.seconds / params.periodSeconds;
}

} // namespace

auto LfoPosition(const Node& node, const SignalInputs& inputs) -> double
{
    const double cycles = CyclesSoFar(node, inputs);
    return cycles - std::floor(cycles);
}

auto LfoValueAt(const LfoParams& params, double position) -> float
{
    const double x = position + params.phase;
    return nodes::Shape(params.shape, x - std::floor(x));
}

auto LfoCurve(const LfoParams& params, int count) -> std::vector<float>
{
    std::vector<float> curve;
    for (int i = 0; i < count; ++i)
        curve.push_back(LfoValueAt(params, static_cast<double>(i) / count));
    return curve;
}

} // namespace gv::model

namespace gv::model::nodes {

constexpr const char* kOutputHelp[] = {
    "Its number now, from 0 to 1. Wire it into any slider.",
};

constexpr NodeHelp kHelp{
    .what = "A number that rises and falls by itself, over and over.",
    .next = "Wire it into a slider to make it sway. Wire a Beat's Tempo in to match the music.",
    .outputs = kOutputHelp,
};

/// A number from 0 to 1 that rises and falls in a loop: in time with a Beat node's tempo wired
/// in, else the MIDI clock while it runs, else every few seconds.
auto LfoDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Lfo;
    def.jsonName = "lfo";
    def.idPrefix = "lfo";
    def.displayName = "LFO";
    def.help = kHelp;
    def.defaults = LfoParams{};

    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.params = kParams;
    def.followWires = MarkWiredInputs;
    def.signal = LfoOutput;

    def.checkParams = CheckLfoParams;
    def.write = WriteLfo;
    def.read = ReadLfo;
    return def;
}

} // namespace gv::model::nodes

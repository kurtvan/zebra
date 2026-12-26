// The Beat node: follows the beat of the audio wired in and puts out three numbers, its pulse,
// phase and tempo, from one tracker. The engine does the listening (engine/BeatTracker,
// engine/BeatPulse) and hands the numbers over in SignalInputs::levels, by SignalKey.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <array>
#include <iterator>

namespace gv::model {

auto BeatTempoFromBpm(double bpm) -> float
{
    const double spread = (bpm - kBeatTempoLowBpm) / (kBeatTempoHighBpm - kBeatTempoLowBpm);
    return static_cast<float>(std::clamp(spread, 0.0, 1.0));
}

auto BpmFromBeatTempo(float tempo) -> double
{
    const double spread = std::clamp(static_cast<double>(tempo), 0.0, 1.0);
    return kBeatTempoLowBpm + spread * (kBeatTempoHighBpm - kBeatTempoLowBpm);
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

constexpr std::array<OutputDef, 3> kOutputs{{
    {"pulse", PortKind::Number},
    {"phase", PortKind::Number},
    {"tempo", PortKind::Number},
}};

constexpr const char* kShapeNames[] = {"exponential", "linear", "gate"};

/// A ParamDef's get and set for one of the Beat's settings.
template<double BeatParams::* Member>
constexpr auto Get = [](const Node& node, const ParamDef&) {
    return static_cast<float>(ParamsOf<BeatParams>(node).*Member);
};
template<double BeatParams::* Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) {
    ParamsOf<BeatParams>(node).*Member = ParamToDouble(value);
};

constexpr ParamDef kParams[] = {
    {.name = "decayBeats",
     .label = "Decay",
     .low = 0.05f,
     .high = 1.0f,
     .get = Get<&BeatParams::decayBeats>,
     .set = Set<&BeatParams::decayBeats>,
     .format = "decay %.2f beat",
     .tooltip = "How long the pulse takes to fall, in beats, so it looks the same at any tempo.",
     .undo = "Change Beat Decay"},
    {.name = "leadMs",
     .label = "Lead",
     .high = 200.0f,
     .get = Get<&BeatParams::leadMs>,
     .set = Set<&BeatParams::leadMs>,
     .format = "lead %.0f ms",
     .tooltip = "How early a beat fires once the tempo is locked, so the flash lands as the beat "
                "is heard.",
     .undo = "Change Beat Lead",
     .visible = [](const Node& node) { return !ParamsOf<BeatParams>(node).measuredLead; }},
};

void CheckBeatParams(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<BeatParams>(node);
    CheckRange(errors, node, "decay", params.decayBeats, 0.05, 1.0, "0.05 and 1 beat");
    CheckRange(errors, node, "lead", params.leadMs, 0.0, 200.0, "0 and 200 ms");
}

/// Output `output`'s number, as the engine worked it out this tick; 0 before any.
auto ReadBeatOutput(const Node& node, const SignalInputs& inputs, int output) -> float
{
    const auto found = inputs.levels.find(SignalKey(node.id, output));
    return found != inputs.levels.end() ? found->second : 0.f;
}

void WriteBeat(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<BeatParams>(node);
    object["shape"] = kShapeNames[static_cast<size_t>(params.shape)];
    object["decayBeats"] = params.decayBeats;
    object["followStrength"] = params.followStrength;
    object["measuredLead"] = params.measuredLead;
    object["leadMs"] = params.leadMs;
}

void ReadShape(const nlohmann::json& object,
               PulseShape& shape,
               const std::string& path,
               std::vector<Issue>& issues)
{
    std::string name = kShapeNames[static_cast<size_t>(shape)];
    ReadField(object, "shape", name, path, issues);

    const auto* found = std::ranges::find(kShapeNames, name);
    const bool known = found != std::end(kShapeNames);

    if (!known)
    {
        issues.push_back(
            JsonError(path + "/shape",
                      "unknown shape \"" + name + "\" (expected exponential, linear or gate)"));
        return;
    }

    shape = static_cast<PulseShape>(found - std::begin(kShapeNames));
}

void ReadBeat(const nlohmann::json& object,
              Node& node,
              const std::string& path,
              std::vector<Issue>& issues)
{
    auto& params = ParamsOf<BeatParams>(node);
    ReadShape(object, params.shape, path, issues);
    ReadField(object, "decayBeats", params.decayBeats, path, issues);
    ReadField(object, "followStrength", params.followStrength, path, issues);
    ReadField(object, "measuredLead", params.measuredLead, path, issues);
    ReadField(object, "leadMs", params.leadMs, path, issues);
}

} // namespace

constexpr const char* kInputHelp[] = {
    "The sound to find the beat in, usually from Audio In.",
};

constexpr const char* kOutputHelp[] = {
    "Jumps up on each beat, then falls. Wire it into anything that should flash or kick.",
    "Climbs from 0 to 1 from each beat to the next. Wire it into an LFO's Beat phase.",
    "How fast the music is. Wire it into an LFO's Tempo to keep them in time.",
};

constexpr NodeHelp kHelp{
    .what = "Finds the beat in the music.",
    .next = "Wire its Pulse into a size or a brightness to make it jump on every beat.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// Three numbers that follow the music's beat: a pulse on each beat, the phase between beats, and
/// the tempo.
auto BeatDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Beat;
    def.jsonName = "beat";
    def.idPrefix = "beat";
    def.displayName = "Beat";
    def.help = kHelp;
    def.defaults = BeatParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.outputsFor = [](const Node&) { return std::span<const OutputDef>(kOutputs); };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Audio; };
    def.params = kParams;
    def.checkParams = CheckBeatParams;
    def.outputSignal = ReadBeatOutput;
    def.write = WriteBeat;
    def.read = ReadBeat;
    return def;
}

} // namespace gv::model::nodes

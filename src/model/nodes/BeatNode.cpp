// The Beat node: follows the beat of the audio wired in and puts out a number, its pulse, phase or
// tempo. The engine does the listening (engine/BeatTracker, engine/BeatPulse) and hands the number
// over in SignalInputs::levels.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kOutputNames[] = {"pulse", "phase", "tempo"};
constexpr const char* kShapeNames[] = {"exponential", "linear", "gate"};

constexpr ParamDef kParams[] = {
    {.name = "decayBeats",
     .label = "Decay",
     .low = 0.05f,
     .high = 1.0f,
     .get =
         [](const Node& node, const ParamDef&) {
             return static_cast<float>(ParamsOf<BeatParams>(node).decayBeats);
         },
     .set = [](Node& node,
               const ParamDef&,
               float value) { ParamsOf<BeatParams>(node).decayBeats = ParamToDouble(value); },
     .format = "decay %.2f beat",
     .tooltip = "How long the pulse takes to fall, in beats, so it looks the same at any tempo.",
     .undo = "Change Beat Decay",
     .visible =
         [](const Node& node) { return ParamsOf<BeatParams>(node).output == BeatOutput::Pulse; }},
    {.name = "leadMs",
     .label = "Lead",
     .high = 200.0f,
     .get = [](const Node& node,
               const ParamDef&) { return static_cast<float>(ParamsOf<BeatParams>(node).leadMs); },
     .set = [](Node& node,
               const ParamDef&,
               float value) { ParamsOf<BeatParams>(node).leadMs = ParamToDouble(value); },
     .format = "lead %.0f ms",
     .tooltip = "How early a beat fires once the tempo is locked, so the flash lands as the beat "
                "is heard.",
     .undo = "Change Beat Lead",
     .visible = [](const Node& node) { return !ParamsOf<BeatParams>(node).measuredLead; }},
};

/// `name`'s index in `names`, or an issue naming what was expected.
template<typename Enum, size_t Count>
void ReadChoice(const nlohmann::json& object,
                const char* key,
                const char* const (&names)[Count],
                Enum& value,
                const std::string& path,
                std::vector<Issue>& issues)
{
    std::string name = names[static_cast<size_t>(value)];
    ReadField(object, key, name, path, issues);

    const auto* found = std::ranges::find_if(names, [&](const char* each) { return name == each; });

    if (found == std::end(names))
    {
        issues.push_back(
            JsonError(path + "/" + key, "unknown " + std::string(key) + " \"" + name + "\""));
        return;
    }

    value = static_cast<Enum>(found - std::begin(names));
}

void CheckBeatParams(const Node& node, std::vector<GraphError>& errors)
{
    const auto& params = ParamsOf<BeatParams>(node);
    CheckRange(errors, node, "decay", params.decayBeats, 0.05, 1.0, "0.05 and 1 beat");
    CheckRange(errors, node, "lead", params.leadMs, 0.0, 200.0, "0 and 200 ms");
}

void WriteBeat(const Node& node, nlohmann::json& object)
{
    const auto& params = ParamsOf<BeatParams>(node);
    object["output"] = kOutputNames[static_cast<size_t>(params.output)];
    object["shape"] = kShapeNames[static_cast<size_t>(params.shape)];
    object["decayBeats"] = params.decayBeats;
    object["followStrength"] = params.followStrength;
    object["measuredLead"] = params.measuredLead;
    object["leadMs"] = params.leadMs;
}

void ReadBeat(const nlohmann::json& object,
              Node& node,
              const std::string& path,
              std::vector<Issue>& issues)
{
    auto& params = ParamsOf<BeatParams>(node);
    ReadChoice(object, "output", kOutputNames, params.output, path, issues);
    ReadChoice(object, "shape", kShapeNames, params.shape, path, issues);
    ReadField(object, "decayBeats", params.decayBeats, path, issues);
    ReadField(object, "followStrength", params.followStrength, path, issues);
    ReadField(object, "measuredLead", params.measuredLead, path, issues);
    ReadField(object, "leadMs", params.leadMs, path, issues);
}

} // namespace

/// A number that follows the music's beat: a pulse on each beat, the phase between beats, or the
/// tempo.
auto BeatDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Beat;
    def.jsonName = "beat";
    def.idPrefix = "beat";
    def.displayName = "Beat";
    def.defaults = BeatParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Audio; };
    def.params = kParams;
    def.checkParams = CheckBeatParams;
    def.signal = [](const Node& node, const SignalInputs& inputs) {
        const auto it = inputs.levels.find(node.id);
        return it != inputs.levels.end() ? it->second : 0.0f;
    };
    def.write = WriteBeat;
    def.read = ReadBeat;
    return def;
}

} // namespace gv::model::nodes

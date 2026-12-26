#include "model/nodes/ThresholdNode.hpp"
#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model {

auto ThresholdOn(bool wasOn, float input, float level, float hysteresis) -> bool
{
    if (wasOn)
        return !(input < level - hysteresis);
    return input > level;
}

} // namespace gv::model

namespace gv::model::nodes {

namespace {

/// A ParamDef's get and set for one of the Threshold's settings.
template <float ThresholdParams::*Member>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<ThresholdParams>(node).*Member; };
template <float ThresholdParams::*Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<ThresholdParams>(node).*Member = value; };

constexpr ParamDef kParams[] = {
    {.name = "input",
     .label = "Input",
     .get = Get<&ThresholdParams::input>,
     .set = Set<&ThresholdParams::input>,
     .format = "in %.2f",
     .tooltip = "Wire a number in, like an Envelope or an LFO, or set one here to use while nothing is wired.",
     .undo = "Change Threshold Input",
     .passThrough = true},
    {.name = "level",
     .label = "Level",
     .get = Get<&ThresholdParams::level>,
     .set = Set<&ThresholdParams::level>,
     .format = "level %.2f",
     .tooltip = "It turns on when the input rises above this. Lower turns on more easily.",
     .undo = "Change Threshold Level"},
    {.name = "hysteresis",
     .label = "Hysteresis",
     .high = 0.5f,
     .get = Get<&ThresholdParams::hysteresis>,
     .set = Set<&ThresholdParams::hysteresis>,
     .format = "hysteresis %.2f",
     .tooltip = "How far the input must drop below Level before it turns off. Higher stops it "
                "flickering on and off.",
     .undo = "Change Threshold Hysteresis"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Turns a number into on or off: on above the Level, off when it falls back.",
    .next = "Wire an Envelope in, and this into a checkbox, to switch it with loud sounds.",
    .outputs = kSwitchOutputHelp,
};

/// On (1) or off (0): on once the number wired in is above Level, off again once it falls below Level -
/// Hysteresis. Whether it was on is its value last frame (SignalInputs::previous), which the engine keeps per
/// scene.
auto ThresholdDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Threshold;
    def.jsonName = "threshold";
    def.idPrefix = "threshold";
    def.displayName = "Threshold";
    def.help = kHelp;
    def.defaults = ThresholdParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Number; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const auto& params = ParamsOf<ThresholdParams>(node);
        CheckRange(errors, node, "the input's number", params.input, 0.0, 1.0, "0 and 1");
        CheckRange(errors, node, "the level", params.level, 0.0, 1.0, "0 and 1");
        CheckRange(errors, node, "the hysteresis", params.hysteresis, 0.0, 0.5, "0 and 0.5");
    };
    def.signal = [](const Node& node, const SignalInputs& inputs) {
        const auto& params = ParamsOf<ThresholdParams>(node);
        const auto it = inputs.previous.find(node.id);
        const bool wasOn = it != inputs.previous.end() && it->second >= 0.5f;
        return ThresholdOn(wasOn, params.input, params.level, params.hysteresis) ? 1.0f : 0.0f;
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<ThresholdParams>(node);
        object["input"] = params.input;
        object["level"] = params.level;
        object["hysteresis"] = params.hysteresis;
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        auto& params = ParamsOf<ThresholdParams>(node);
        ReadField(object, "input", params.input, path, issues);
        ReadField(object, "level", params.level, path, issues);
        ReadField(object, "hysteresis", params.hysteresis, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

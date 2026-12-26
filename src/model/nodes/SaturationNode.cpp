#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

constexpr ParamDef kParams[] = {
    {.name = "saturation",
     .label = "Saturation",
     .low = 0.0f,
     .high = 2.0f,
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<SaturationParams>(node).saturation; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<SaturationParams>(node).saturation = value; },
     .tooltip = "How strong the colours are. 0 is black and white, 1 leaves them as they are.",
     .undo = "Change Saturation"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Makes colours stronger or weaker, all the way down to black and white.",
    .next = "Wire an Envelope into it to bring the colour in with the music.",
    .inputs = kEffectInputHelp,
    .outputs = kEffectOutputHelp,
};

auto SaturationDef() -> NodeDef
{
    NodeDef def = EffectBase(NodeType::Saturation, "saturation", "saturation", "Saturation", SaturationParams{});
    def.help = kHelp;
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckRange(errors, node, "saturation", ParamsOf<SaturationParams>(node).saturation, 0.0, 2.0, "0 and 2");
    };
    def.write = [](const Node& node, nlohmann::json& object) { object["saturation"] = ParamsOf<SaturationParams>(node).saturation; };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadField(object, "saturation", ParamsOf<SaturationParams>(node).saturation, path, issues);
    };
    def.pass = [](const Node& node) { return EffectPass{NodeType::Saturation, ParamsOf<SaturationParams>(node).saturation, 0.0f, false}; };
    // From the pixel's grey (0) through itself (1) to twice as colourful (2).
    def.shader = "color = mix(vec3(dot(color, lumaWeights)), color, param.x);";
    return def;
}

} // namespace gv::model::nodes

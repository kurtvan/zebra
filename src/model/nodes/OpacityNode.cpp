#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

constexpr const char* kFormerJsonNames[] = {"mix"};

constexpr ParamDef kParams[] = {
    {.name = "opacity",
     .label = "Opacity",
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<OpacityParams>(node).opacity; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<OpacityParams>(node).opacity = value; },
     .format = "opacity %.2f",
     .tooltip = "How solid the picture is. At 0 it can't be seen, at 1 it's all there.",
     .undo = "Change Opacity"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "Makes a picture see-through, so what's behind it shows.",
    .next = "Wire it into a preset's On top, or a Blend's B with Mode On top and Amount 1.",
    .inputs = kEffectInputHelp,
    .outputs = kEffectOutputHelp,
};

/// How strongly a video goes into the preset input it's wired to.
auto OpacityDef() -> NodeDef
{
    NodeDef def = EffectBase(NodeType::Opacity, "opacity", "opacity", "Opacity", OpacityParams{});
    def.help = kHelp;
    def.formerJsonNames = kFormerJsonNames;
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckRange(errors, node, "opacity", ParamsOf<OpacityParams>(node).opacity, 0.0, 1.0, "0 and 1");
    };
    def.write = [](const Node& node, nlohmann::json& object) { object["opacity"] = ParamsOf<OpacityParams>(node).opacity; };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadField(object, "opacity", ParamsOf<OpacityParams>(node).opacity, path, issues);
    };
    def.pass = [](const Node& node) { return EffectPass{NodeType::Opacity, ParamsOf<OpacityParams>(node).opacity, 0.0f, false}; };
    // How strongly the video goes into the preset input: the branch's alpha.
    def.shader = "alpha *= param.x;";
    return def;
}

} // namespace gv::model::nodes

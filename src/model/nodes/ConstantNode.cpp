#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

constexpr ParamDef kParams[] = {
    {.name = "value",
     .label = "Value",
     .low = -10.0f,
     .high = 10.0f,
     .get = [](const Node& node, const ParamDef&) { return ParamsOf<ConstantParams>(node).value; },
     .set = [](Node& node, const ParamDef&, float value) { ParamsOf<ConstantParams>(node).value = value; },
     .format = "%.2f",
     .tooltip = "The number at every point. Wire a number in to change them all at once.",
     .undo = "Change Constant",
     .passThrough = true},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "A field with the same number at every point.",
    .next = "Wire an LFO into Value, and this into Field maths, to change a whole pattern at "
            "once.",
    .outputs = kFieldOutputHelp,
};

/// A field with the same number at every point: how a Number (an LFO's, say) becomes a field.
auto ConstantDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Constant;
    def.jsonName = "constant";
    def.idPrefix = "constant";
    def.displayName = "Constant";
    def.help = kHelp;
    def.defaults = ConstantParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Field; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) { CheckParamRanges(kParams, node, errors); };
    def.write = [](const Node& node, nlohmann::json& object) { WriteParams(kParams, node, object); };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template <float BoxParams::*Field>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<BoxParams>(node).*Field; };
template <float BoxParams::*Field>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<BoxParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "sizeX", .label = "Width", .low = 0.01f, .high = 100.0f, .get = Get<&BoxParams::sizeX>, .set = Set<&BoxParams::sizeX>,
     .format = "width %.2f", .logarithmic = true, .tooltip = "How wide the box is, left to right.", .undo = "Change Box Width"},
    {.name = "sizeY", .label = "Height", .low = 0.01f, .high = 100.0f, .get = Get<&BoxParams::sizeY>, .set = Set<&BoxParams::sizeY>,
     .format = "height %.2f", .logarithmic = true, .tooltip = "How tall the box is.", .undo = "Change Box Height"},
    {.name = "sizeZ", .label = "Depth", .low = 0.01f, .high = 100.0f, .get = Get<&BoxParams::sizeZ>, .set = Set<&BoxParams::sizeZ>,
     .format = "depth %.2f", .logarithmic = true, .tooltip = "How deep the box is, front to back.", .undo = "Change Box Depth"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "A box: a solid 3D shape.",
    .next = "Wire it into a Camera to see it.",
    .outputs = kObjectOutputHelp,
};

/// A box centred on the origin: a 3D object for a Camera.
auto BoxDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Box;
    def.jsonName = "box";
    def.idPrefix = "box";
    def.displayName = "Box";
    def.help = kHelp;
    def.defaults = BoxParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.hasSurface = true;
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) { CheckParamRanges(kParams, node, errors); };
    def.write = [](const Node& node, nlohmann::json& object) { WriteParams(kParams, node, object); };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

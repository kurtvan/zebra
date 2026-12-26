// The Plane node: a flat sheet, a floor or a table top.
// scene3d/Meshes.hpp turns it into triangles for a Camera.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float PlaneParams::* Field>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<PlaneParams>(node).*Field; };
template<float PlaneParams::* Field>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<PlaneParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "sizeX",
     .label = "Width",
     .low = 0.01f,
     .high = 1000.0f,
     .get = Get<&PlaneParams::sizeX>,
     .set = Set<&PlaneParams::sizeX>,
     .format = "width %.2f",
     .logarithmic = true,
     .tooltip = "How wide the plane is, left to right.",
     .undo = "Change Plane Width"},
    {.name = "sizeZ",
     .label = "Depth",
     .low = 0.01f,
     .high = 1000.0f,
     .get = Get<&PlaneParams::sizeZ>,
     .set = Set<&PlaneParams::sizeZ>,
     .format = "depth %.2f",
     .logarithmic = true,
     .tooltip = "How deep the plane is, front to back.",
     .undo = "Change Plane Depth"},
    {.name = "divisions",
     .label = "Divisions",
     .low = 1.0f,
     .high = 128.0f,
     .get = Get<&PlaneParams::divisions>,
     .set = Set<&PlaneParams::divisions>,
     .format = "divisions %.0f",
     .integer = true,
     .tooltip =
         "How many pieces it's cut into along each side. While it's flat, it looks the same "
         "with 1.",
     .undo = "Change Plane Divisions"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "A flat 3D sheet, like a floor.",
    .next = "Wire it into a Camera to see it, with other shapes standing on it.",
    .outputs = kObjectOutputHelp,
};

/// A flat sheet lying level at the origin: a 3D object for a Camera.
auto PlaneDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Plane;
    def.jsonName = "plane";
    def.idPrefix = "plane";
    def.displayName = "Plane";
    def.help = kHelp;
    def.defaults = PlaneParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.hasSurface = true;
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        CheckParamRanges(kParams, node, errors);
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        WriteParams(kParams, node, object);
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path,
                  std::vector<Issue>& issues) { ReadParams(kParams, object, node, path, issues); };
    return def;
}

} // namespace gv::model::nodes

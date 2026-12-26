// The Sphere node: a ball with a radius.
// scene3d/Meshes.hpp turns it into triangles for a Camera.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float SphereParams::* Field>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<SphereParams>(node).*Field; };
template<float SphereParams::* Field>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<SphereParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "radius",
     .label = "Radius",
     .low = 0.01f,
     .high = 100.0f,
     .get = Get<&SphereParams::radius>,
     .set = Set<&SphereParams::radius>,
     .format = "radius %.2f",
     .logarithmic = true,
     .tooltip = "How big the sphere is, from its centre to its surface.",
     .undo = "Change Sphere Radius"},
    {.name = "detail",
     .label = "Detail",
     .low = 3.0f,
     .high = 128.0f,
     .get = Get<&SphereParams::detail>,
     .set = Set<&SphereParams::detail>,
     .format = "detail %.0f",
     .integer = true,
     .tooltip = "How many flat faces it is made of, counted round its middle. Low looks angular.",
     .undo = "Change Sphere Detail"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "A ball: a round 3D shape.",
    .next = "Wire it into a Camera to see it.",
    .outputs = kObjectOutputHelp,
};

/// A ball centred on the origin: a 3D object for a Camera.
auto SphereDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Sphere;
    def.jsonName = "sphere";
    def.idPrefix = "sphere";
    def.displayName = "Sphere";
    def.help = kHelp;
    def.defaults = SphereParams{};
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

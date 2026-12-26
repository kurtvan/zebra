// The Torus node: a ring with a round tube, like a doughnut.
// scene3d/Meshes.hpp turns it into triangles for a Camera.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float TorusParams::* Field>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<TorusParams>(node).*Field; };
template<float TorusParams::* Field>
constexpr auto Set =
    [](Node& node, const ParamDef&, float value) { ParamsOf<TorusParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "ringRadius",
     .label = "Ring radius",
     .low = 0.01f,
     .high = 100.0f,
     .get = Get<&TorusParams::ringRadius>,
     .set = Set<&TorusParams::ringRadius>,
     .format = "ring radius %.2f",
     .logarithmic = true,
     .tooltip = "How big the ring is, from its centre to the middle of its tube.",
     .undo = "Change Torus Ring Radius"},
    {.name = "tubeRadius",
     .label = "Tube radius",
     .low = 0.01f,
     .high = 100.0f,
     .get = Get<&TorusParams::tubeRadius>,
     .set = Set<&TorusParams::tubeRadius>,
     .format = "tube radius %.2f",
     .logarithmic = true,
     .tooltip = "How thick the tube is, from its middle to its surface.",
     .undo = "Change Torus Tube Radius"},
    {.name = "detail",
     .label = "Detail",
     .low = 3.0f,
     .high = 128.0f,
     .get = Get<&TorusParams::detail>,
     .set = Set<&TorusParams::detail>,
     .format = "detail %.0f",
     .integer = true,
     .tooltip = "How many flat faces it is made of, counted round the ring. Low looks angular.",
     .undo = "Change Torus Detail"},
};

} // namespace

constexpr NodeHelp kHelp{
    .what = "A 3D ring, like a doughnut.",
    .next = "Wire it into a Camera to see it.",
    .outputs = kObjectOutputHelp,
};

/// A ring standing around the origin: a 3D object for a Camera.
auto TorusDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Torus;
    def.jsonName = "torus";
    def.idPrefix = "torus";
    def.displayName = "Torus";
    def.help = kHelp;
    def.defaults = TorusParams{};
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

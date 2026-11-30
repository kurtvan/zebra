#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template <float TerrainParams::*Field>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<TerrainParams>(node).*Field; };
template <float TerrainParams::*Field>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<TerrainParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "height",
     .label = "Height",
     .get = Get<&TerrainParams::height>,
     .set = Set<&TerrainParams::height>,
     .format = "height %.2f",
     .tooltip = "How tall the mountains are.",
     .undo = "Change Terrain Height"},
    {.name = "roughness",
     .label = "Roughness",
     .get = Get<&TerrainParams::roughness>,
     .set = Set<&TerrainParams::roughness>,
     .format = "roughness %.2f",
     .tooltip = "Smooth rolling hills (low) to jagged, rocky peaks (high).",
     .undo = "Change Terrain Roughness"},
    {.name = "scale",
     .label = "Scale",
     .low = 0.25f,
     .high = 4.0f,
     .get = Get<&TerrainParams::scale>,
     .set = Set<&TerrainParams::scale>,
     .format = "scale %.2f",
     .logarithmic = true,
     .tooltip = "How wide the mountains are: 2 is twice as wide.",
     .undo = "Change Terrain Scale"},
    {.name = "seed",
     .label = "Seed",
     .high = 99.0f,
     .get = Get<&TerrainParams::seed>,
     .set = Set<&TerrainParams::seed>,
     .format = "seed %.0f",
     .integer = true,
     .tooltip = "Which mountains: each number is a different landscape.",
     .undo = "Change Terrain Seed"},
};

} // namespace

/// Endless fractal mountains, carved into a valley along the camera's path: a 3D shape for a 3D View.
auto TerrainDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Terrain;
    def.jsonName = "terrain";
    def.idPrefix = "terrain";
    def.displayName = "Terrain";
    def.defaults = TerrainParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const auto& params = ParamsOf<TerrainParams>(node);
        CheckRange(errors, node, "height", params.height, 0.0, 1.0, "0 and 1");
        CheckRange(errors, node, "roughness", params.roughness, 0.0, 1.0, "0 and 1");
        CheckRange(errors, node, "scale", params.scale, 0.25, 4.0, "0.25 and 4");
        CheckRange(errors, node, "seed", params.seed, 0.0, 99.0, "0 and 99");
    };
    def.write = [](const Node& node, nlohmann::json& object) { WriteParams(kParams, node, object); };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

// The Field shape node's model side: a 3D field in, a solid 3D object out, for a Camera. The Camera finds
// its surface by marching rays (scene3d/FieldSurfaces); its canvas UI is app/nodes/FieldShapeNode.cpp.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

template<float FieldShapeParams::* Member>
constexpr auto Get =
    [](const Node& node, const ParamDef&) { return ParamsOf<FieldShapeParams>(node).*Member; };
template<float FieldShapeParams::* Member>
constexpr auto Set = [](Node& node, const ParamDef&, float value) {
    ParamsOf<FieldShapeParams>(node).*Member = value;
};

constexpr const char* kLevelTooltip =
    "The shape fills the space where the field is below this number. Raise it to grow the shape.";

constexpr ParamDef kParams[] = {
    {.name = "level",
     .label = "Level",
     .low = -10.0f,
     .high = 10.0f,
     .get = Get<&FieldShapeParams::level>,
     .set = Set<&FieldShapeParams::level>,
     .format = "below %.2f",
     .tooltip = kLevelTooltip,
     .undo = "Change Field Shape Level"},
    {.name = "red",
     .label = "Red",
     .get = Get<&FieldShapeParams::red>,
     .set = Set<&FieldShapeParams::red>,
     .format = "red %.2f",
     .tooltip = "How much red is in the shape's colour.",
     .undo = "Change Field Shape Colour"},
    {.name = "green",
     .label = "Green",
     .get = Get<&FieldShapeParams::green>,
     .set = Set<&FieldShapeParams::green>,
     .format = "green %.2f",
     .tooltip = "How much green is in the shape's colour.",
     .undo = "Change Field Shape Colour"},
    {.name = "blue",
     .label = "Blue",
     .get = Get<&FieldShapeParams::blue>,
     .set = Set<&FieldShapeParams::blue>,
     .format = "blue %.2f",
     .tooltip = "How much blue is in the shape's colour.",
     .undo = "Change Field Shape Colour"},
};

} // namespace

/// The space where the field wired in is below a level, as a solid 3D object. Nothing wired: nothing.
auto FieldShapeDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::FieldShape;
    def.jsonName = "fieldShape";
    def.idPrefix = "shape";
    def.displayName = "Field shape";
    def.defaults = FieldShapeParams{};

    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Field; };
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

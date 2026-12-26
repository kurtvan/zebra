// The Transform node: places a 3D object, or a whole arrangement of them. scene3d/Scene3d.cpp composes the
// transforms on an object's way to a Camera, so moving one never rebuilds a mesh.

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

namespace gv::model::nodes {

namespace {

/// A slider for one member of TransformParams, the same for every axis but its names and tooltip.
template<float TransformParams::* Field>
constexpr auto Setting(const char* name, const char* label, const char* format, const char* tooltip)
    -> ParamDef
{
    return {.name = name,
            .label = label,
            .get = [](const Node& node,
                      const ParamDef&) { return ParamsOf<TransformParams>(node).*Field; },
            .set = [](Node& node, const ParamDef&,
                      float value) { ParamsOf<TransformParams>(node).*Field = value; },
            .format = format,
            .tooltip = tooltip};
}

constexpr auto Move(ParamDef setting) -> ParamDef
{
    setting.low = -100.0f;
    setting.high = 100.0f;
    setting.undo = "Move 3D Object";
    return setting;
}

constexpr auto Rotate(ParamDef setting) -> ParamDef
{
    setting.low = -180.0f;
    setting.high = 180.0f;
    setting.undo = "Rotate 3D Object";
    return setting;
}

constexpr auto Scale(ParamDef setting) -> ParamDef
{
    setting.low = 0.01f;
    setting.high = 100.0f;
    setting.logarithmic = true;
    setting.undo = "Scale 3D Object";
    return setting;
}

constexpr ParamDef kParams[] = {
    Move(Setting<&TransformParams::moveX>("moveX",
                                          "Move X",
                                          "move x %.2f",
                                          "Moves it left (below 0) or right.")),
    Move(Setting<&TransformParams::moveY>("moveY",
                                          "Move Y",
                                          "move y %.2f",
                                          "Moves it down (below 0) or up.")),
    Move(Setting<&TransformParams::moveZ>(
        "moveZ",
        "Move Z",
        "move z %.2f",
        "Moves it away (below 0) or towards the camera, when that looks straight ahead.")),
    Rotate(Setting<&TransformParams::rotateX>(
        "rotateX",
        "Rotate X",
        "rotate x %.0f°",
        "Tips it over backwards (below 0) or forwards.")),
    Rotate(Setting<&TransformParams::rotateY>("rotateY",
                                              "Rotate Y",
                                              "rotate y %.0f°",
                                              "Spins it like a top.")),
    Rotate(Setting<&TransformParams::rotateZ>("rotateZ",
                                              "Rotate Z",
                                              "rotate z %.0f°",
                                              "Rolls it like a wheel seen from the front.")),
    Scale(
        Setting<&TransformParams::scale>("scale",
                                         "Scale",
                                         "scale %.2f",
                                         "Makes all of it bigger or smaller; 1 is its own size.")),
    Scale(
        Setting<&TransformParams::scaleX>("scaleX",
                                          "Scale X",
                                          "scale x %.2f",
                                          "Makes it wider or narrower. 1 is its own width.")),
    Scale(
        Setting<&TransformParams::scaleY>("scaleY",
                                          "Scale Y",
                                          "scale y %.2f",
                                          "Makes it taller or shorter. 1 is its own height.")),
    Scale(
        Setting<&TransformParams::scaleZ>("scaleZ",
                                          "Scale Z",
                                          "scale z %.2f",
                                          "Makes it deeper or shallower, front to back. 1 is "
                                          "its own depth.")),
};

} // namespace

constexpr const char* kInputHelp[] = {
    "The 3D object to move: a Box, a Light, or several from Join objects.",
};

constexpr const char* kOutputHelp[] = {
    "The object in its new place. Wire it into a Camera, or into another Transform.",
};

constexpr NodeHelp kHelp{
    .what = "Moves, turns or resizes a 3D object.",
    .next = "Wire a Box in and this into a Camera, then an LFO into Rotate Y to turn it back "
            "and forth.",
    .inputs = kInputHelp,
    .outputs = kOutputHelp,
};

/// Scales, then rotates, then moves the 3D object wired into it, about the origin.
auto TransformDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Transform;
    def.jsonName = "transform";
    def.idPrefix = "transform";
    def.displayName = "Transform";
    def.help = kHelp;
    def.defaults = TransformParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.inputCount = [](const Node&) { return 1; };
    def.inputKind = [](const Node&, int) { return PortKind::Scene3D; };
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

#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <cstdio>

namespace gv::model::nodes {

namespace {

template <float CameraParams::*Field>
constexpr auto Get = [](const Node& node, const ParamDef&) { return ParamsOf<CameraParams>(node).*Field; };
template <float CameraParams::*Field>
constexpr auto Set = [](Node& node, const ParamDef&, float value) { ParamsOf<CameraParams>(node).*Field = value; };

constexpr ParamDef kParams[] = {
    {.name = "speed",
     .label = "Travel speed",
     .get = Get<&CameraParams::speed>,
     .set = Set<&CameraParams::speed>,
     .format = "speed %.2f",
     .tooltip = "How fast the camera travels along its path; 0 stands still.",
     .undo = "Change Camera Speed"},
    {.name = "sway",
     .label = "Sway",
     .get = Get<&CameraParams::sway>,
     .set = Set<&CameraParams::sway>,
     .format = "sway %.2f",
     .tooltip = "How much the path winds left and right. The terrain's valley follows it.",
     .undo = "Change Camera Sway"},
    {.name = "height",
     .label = "Height above ground",
     .get = Get<&CameraParams::height>,
     .set = Set<&CameraParams::height>,
     .format = "height %.2f",
     .tooltip = "How high above the ground the camera rides.",
     .undo = "Change Camera Height"},
    {.name = "pitch",
     .label = "Look up",
     .low = -45.0f,
     .high = 45.0f,
     .get = Get<&CameraParams::pitch>,
     .set = Set<&CameraParams::pitch>,
     .format = "look up %.0f°",
     .tooltip = "Looks up (positive) or down (negative) from the way it travels.",
     .undo = "Change Camera Look"},
    {.name = "yaw",
     .label = "Look right",
     .low = -90.0f,
     .high = 90.0f,
     .get = Get<&CameraParams::yaw>,
     .set = Set<&CameraParams::yaw>,
     .format = "look right %.0f°",
     .tooltip = "Looks right (positive) or left (negative) from the way it travels.",
     .undo = "Change Camera Look"},
    {.name = "fieldOfView",
     .label = "Field of view",
     .low = 20.0f,
     .high = 120.0f,
     .get = Get<&CameraParams::fieldOfView>,
     .set = Set<&CameraParams::fieldOfView>,
     .format = "field of view %.0f°",
     .tooltip = "How much it sees, top to bottom: wide angle (high) or zoomed in (low).",
     .undo = "Change Camera Field of View"},
};

} // namespace

/// How a 3D View looks at its shape: travelling forever along a winding path, riding over the ground.
auto CameraDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::Camera;
    def.jsonName = "camera";
    def.idPrefix = "camera";
    def.displayName = "Camera";
    def.defaults = CameraParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Scene3D; };
    def.params = kParams;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        for (const auto& param : kParams)
        {
            char range[32];
            std::snprintf(range, sizeof range, "%g and %g", static_cast<double>(param.low), static_cast<double>(param.high));
            CheckRange(errors, node, param.label, param.get(node, param), param.low, param.high, range);
        }
    };
    def.write = [](const Node& node, nlohmann::json& object) { WriteParams(kParams, node, object); };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        ReadParams(kParams, object, node, path, issues);
    };
    return def;
}

} // namespace gv::model::nodes

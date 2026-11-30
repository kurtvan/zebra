#include "model/nodes/NodeDef.hpp"
#include "model/nodes/NodeJson.hpp"

#include <algorithm>
#include <iterator>

namespace gv::model::nodes {

namespace {

constexpr const char* kInputNames[] = {"shape", "camera"}; // by View3dInput
constexpr const char* kResolutionNames[] = {"full", "half", "quarter"};

} // namespace

/// A 3D scene's picture: the shape wired into it, seen through its camera, compiled to one shader
/// (scene3d/Scene3dShader.hpp).
auto View3dDef() -> NodeDef
{
    NodeDef def;
    def.type = NodeType::View3d;
    def.jsonName = "view3d";
    def.idPrefix = "view3d";
    def.displayName = "3D View";
    def.defaults = View3dParams{};
    def.output = [](const Node&) -> std::optional<PortKind> { return PortKind::Picture; };
    def.inputCount = [](const Node&) { return kView3dInputs; };
    def.inputKind = [](const Node&, int) { return PortKind::Scene3D; };
    def.inputNames = kInputNames;
    def.checkParams = [](const Node& node, std::vector<GraphError>& errors) {
        const auto& params = ParamsOf<View3dParams>(node);
        if (std::ranges::find(kView3dLoopBars, params.loopBars) == std::end(kView3dLoopBars))
            errors.push_back({node.id, Label(node) + ": it loops every 1, 2, 4, 8 or 16 bars, or never."});
        if (params.resolution < IsfResolution::Full || params.resolution > IsfResolution::Quarter)
            errors.push_back({node.id, Label(node) + ": its resolution is full, half or a quarter."});
    };
    // Both inputs carry 3D, so a shape into the Camera input (or a camera into Shape) passes the kind check.
    def.checkInGraph = [](const Graph& graph, const Node& node, std::vector<GraphError>& errors) {
        const Node* shape = graph.Upstream(node.id, static_cast<int>(View3dInput::Shape));
        const Node* camera = graph.Upstream(node.id, static_cast<int>(View3dInput::Camera));
        if (shape != nullptr && shape->type == NodeType::Camera)
            errors.push_back({node.id, Label(node) + ": its Shape input takes a shape (a Terrain), not a camera."});
        if (camera != nullptr && camera->type != NodeType::Camera && OutputKind(*camera) == PortKind::Scene3D)
            errors.push_back({node.id, Label(node) + ": its Camera input takes a Camera, not a shape."});
    };
    def.write = [](const Node& node, nlohmann::json& object) {
        const auto& params = ParamsOf<View3dParams>(node);
        object["loopBars"] = params.loopBars;
        object["resolution"] = kResolutionNames[static_cast<size_t>(params.resolution)];
    };
    def.read = [](const nlohmann::json& object, Node& node, const std::string& path, std::vector<Issue>& issues) {
        auto& params = ParamsOf<View3dParams>(node);
        ReadField(object, "loopBars", params.loopBars, path, issues);
        std::string resolution = kResolutionNames[static_cast<size_t>(params.resolution)];
        ReadField(object, "resolution", resolution, path, issues);
        if (const auto* it = std::ranges::find(kResolutionNames, resolution); it != std::end(kResolutionNames))
            params.resolution = static_cast<IsfResolution>(it - std::begin(kResolutionNames));
        else
            issues.push_back(JsonError(path + "/resolution", "unknown resolution \"" + resolution + "\" (expected full, half or quarter)"));
    };
    return def;
}

} // namespace gv::model::nodes

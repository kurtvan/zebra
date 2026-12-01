#include "app/nodes/NodeUi.hpp"

#include <algorithm>

namespace gv::app::nodes {

namespace {

constexpr const char* kResolutions[] = {"Full", "½", "¼"}; // by IsfResolution

} // namespace

auto CameraUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Camera;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    // Its shapes, then its lights, each with a free one at the end (their inputs alternate: CameraShapeInput).
    ui.inputs = [](const model::Node& node, NodeContext&) {
        const int slots = model::ParamsOf<model::CameraParams>(node).slots;
        std::vector<InputSpec> inputs;
        for (int i = 0; i < slots; ++i)
            inputs.push_back({model::CameraShapeInput(i), {}, model::PortKind::Scene3D, "Shape " + std::to_string(i + 1), false,
                              "A shape it draws: a Box, say."});
        for (int i = 0; i < slots; ++i)
            inputs.push_back({model::CameraLightInput(i), {}, model::PortKind::Scene3D, "Light " + std::to_string(i + 1), false,
                              "A light on its shapes. With none wired, a sun lights them."});
        return inputs;
    };

    Control resolution;
    resolution.kind = Control::Kind::Choice;
    resolution.id = "##resolution";
    resolution.label = "Resolution";
    resolution.options = kResolutions;
    resolution.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<model::CameraParams>(node).resolution); };
    resolution.set = [](model::Node& node, double value) {
        model::ParamsOf<model::CameraParams>(node).resolution = static_cast<model::IsfResolution>(std::clamp(static_cast<int>(value), 0, 2));
    };
    resolution.undo = "Change Resolution";
    resolution.tooltip = "Draws smaller and scales it up: ½ is about four times lighter on the GPU than Full.";

    ui.controls = {{Control::Kind::Inputs}, resolution, {Control::Kind::Params}};
    ui.addItems = {{"Camera", nullptr, "Draws the shapes and lights wired into it as a picture, for the Viewport, effects or presets."}};
    return ui;
}

} // namespace gv::app::nodes

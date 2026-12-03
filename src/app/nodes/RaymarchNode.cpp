// The Raymarch node on the canvas: its Height input, resolution, and camera, sun, sky, colour and quality
// sliders. Its model side (ports, params, saving) is model/nodes/RaymarchNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include <algorithm>

namespace gv::app::nodes {

namespace {

constexpr const char* kResolutions[] = {"Full", "½", "¼"}; // by IsfResolution

auto ResolutionControl() -> Control
{
    Control resolution;
    resolution.kind = Control::Kind::Choice;
    resolution.id = "##resolution";
    resolution.label = "Resolution";
    resolution.options = kResolutions;
    resolution.get = [](const model::Node& node) { return static_cast<double>(model::ParamsOf<model::RaymarchParams>(node).resolution); };
    resolution.set = [](model::Node& node, double value) {
        model::ParamsOf<model::RaymarchParams>(node).resolution = static_cast<model::IsfResolution>(std::clamp(static_cast<int>(value), 0, 2));
    };
    resolution.undo = "Change Resolution";
    resolution.tooltip = "Draws smaller and scales it up: ½ is about four times lighter on the GPU than Full.";
    return resolution;
}

} // namespace

auto RaymarchUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Raymarch;
    ui.width = 220.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{{0, {}, model::PortKind::Field, "Height", false,
                                       "The ground's height at each point: a 2D field, such as Noise into Octaves. Its x and y run across the ground."}};
    };
    ui.controls = {{Control::Kind::Inputs}, ResolutionControl(), {Control::Kind::Params}};
    ui.addItems = {{"Raymarch", nullptr,
                    "Draws a field as a 3D landscape seen from a camera, lit by a sun, for the Viewport, effects or presets: the field is the ground's height."}};
    return ui;
}

} // namespace gv::app::nodes

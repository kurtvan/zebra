#include "app/nodes/NodeUi.hpp"
#include "model/SceneObjects.hpp"

#include <algorithm>

namespace gv::app::nodes {

namespace {

constexpr const char* kResolutions[] = {"Full", "½", "¼"}; // by IsfResolution

/// A note when more lights reach it than it draws with: the ones after the 8th are ignored.
auto LightsNote(const model::Node& node, NodeContext& context) -> std::string
{
    const int lights = model::CountObjects(context.SceneGraph(), node).lights;

    if (lights <= model::kMaxCameraLights)
        return {};

    const int ignored = lights - model::kMaxCameraLights;
    const char* verb = ignored == 1 ? "doesn't" : "don't";
    return "Lights after the " + std::to_string(model::kMaxCameraLights) +
           "th are ignored: " + std::to_string(ignored) + " of the " + std::to_string(lights) +
           " wired in " + verb + " light anything.";
}

/// A note when more objects made by fields reach it than it draws.
auto FieldObjectsNote(const model::Node& node, NodeContext& context) -> std::string
{
    const int made = model::CountObjects(context.SceneGraph(), node).madeByFields;

    if (made <= model::kMaxCameraFieldObjects)
        return {};

    return "It draws the first " + std::to_string(model::kMaxCameraFieldObjects) +
           " objects made from fields; " + std::to_string(made) + " are wired in.";
}

} // namespace

auto CameraUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Camera;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node& node, NodeContext&) {
        std::vector<InputSpec> inputs;
        for (int i = 0; i < model::ParamsOf<model::CameraParams>(node).slots; ++i)
            inputs.push_back({i,
                              {},
                              model::PortKind::Scene3D,
                              "Object " + std::to_string(i + 1),
                              false,
                              "A 3D object it sees: a Box, a Field shape, a Field ground, or a "
                              "Light that lights "
                              "the others. Wire them in any order."});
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

    Control lightsNote;
    lightsNote.kind = Control::Kind::Text;
    lightsNote.id = "##lights";
    lightsNote.warning = true;
    lightsNote.text = LightsNote;

    Control fieldObjectsNote;
    fieldObjectsNote.kind = Control::Kind::Text;
    fieldObjectsNote.id = "##fieldObjects";
    fieldObjectsNote.warning = true;
    fieldObjectsNote.text = FieldObjectsNote;

    ui.controls = {{Control::Kind::Inputs},
                   lightsNote,
                   fieldObjectsNote,
                   resolution,
                   {Control::Kind::Params}};
    ui.addItems = {{"Camera", nullptr, "Draws the 3D objects wired into it as a picture, for the Viewport, effects or presets."}};
    return ui;
}

} // namespace gv::app::nodes

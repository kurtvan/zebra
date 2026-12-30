#include "app/nodes/NodeUi.hpp"
#include "model/SceneObjects.hpp"
#include "scene3d/ObjectMiddle.hpp"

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

/// True if a wire goes into its Look at.
auto IsLookingAt(const model::Node& node, NodeContext& context) -> bool
{
    return context.SceneGraph().WireInto(node.id, model::kCameraLookAtInput) != nullptr;
}

auto HasSomewhereToLook(const model::Node& node, NodeContext& context) -> bool
{
    return scene3d::MiddleOfWired(context.SceneGraph(), node, model::kCameraLookAtInput)
        .has_value();
}

/// Says that Look at has taken over from Turn and Tilt, while it has.
auto LookAtNote(const model::Node& node, NodeContext& context) -> std::string
{
    if (!IsLookingAt(node, context) || !HasSomewhereToLook(node, context))
        return {};

    return "Look at is steering the view. Turn and Tilt still steer the flight.";
}

/// Why a wire into Look at does nothing, while it does nothing.
auto NowhereToLookNote(const model::Node& node, NodeContext& context) -> std::string
{
    if (!IsLookingAt(node, context) || HasSomewhereToLook(node, context))
        return {};

    return "Nothing wired into Look at has a place to look at (an endless ground has none), so "
           "Turn and Tilt steer the view.";
}

auto IsRiding(const model::Node& node, NodeContext& context) -> bool
{
    return context.SceneGraph().WireInto(node.id, model::kCameraRideOnInput) != nullptr;
}

/// Why a wire into Ride on does nothing, while it does nothing.
auto NothingToRideNote(const model::Node& node, NodeContext& context) -> std::string
{
    const bool hasSomethingToRide =
        scene3d::MiddleOfWired(context.SceneGraph(), node, model::kCameraRideOnInput).has_value();

    if (!IsRiding(node, context) || hasSomethingToRide)
        return {};

    return "Nothing wired into Ride on has a place to ride (an endless ground has none), so X, "
           "Y and Z are measured in the scene.";
}

/// A line of text under the node's inputs, shown when `text` says anything.
auto Note(const char* id, std::string (*text)(const model::Node&, NodeContext&), bool isWarning)
    -> Control
{
    Control note;
    note.kind = Control::Kind::Text;
    note.id = id;
    note.warning = isWarning;
    note.text = text;
    return note;
}

/// Its inputs: the objects it sees, the one it keeps in the middle and the one it rides.
auto CameraInputs(const model::Node& node, NodeContext&) -> std::vector<InputSpec>
{
    std::vector<InputSpec> inputs;
    const int slots = model::ParamsOf<model::CameraParams>(node).slots;

    for (int i = 0; i < slots; ++i)
        inputs.push_back({i, {}, model::PortKind::Scene3D, "Object " + std::to_string(i + 1)});

    inputs.push_back({model::kCameraLookAtInput, {}, model::PortKind::Scene3D, "Look at"});
    inputs.push_back({model::kCameraRideOnInput, {}, model::PortKind::Scene3D, "Ride on"});
    return inputs;
}

auto ResolutionChoice() -> Control
{
    Control resolution;
    resolution.kind = Control::Kind::Choice;
    resolution.id = "##resolution";
    resolution.setting = "resolution";
    resolution.label = "Resolution";
    resolution.options = kResolutions;
    resolution.get = [](const model::Node& node) {
        const auto& params = model::ParamsOf<model::CameraParams>(node);
        return static_cast<double>(params.resolution);
    };
    resolution.set = [](model::Node& node, double value) {
        auto& params = model::ParamsOf<model::CameraParams>(node);
        const int chosen = std::clamp(static_cast<int>(value), 0, 2);
        params.resolution = static_cast<model::IsfResolution>(chosen);
    };
    resolution.undo = "Change Resolution";
    resolution.tooltip = "Draws a smaller picture and enlarges it. ½ is a little softer, and "
                         "about four times less work for the Mac than Full.";
    return resolution;
}

} // namespace

auto CameraUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Camera;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = CameraInputs;
    ui.controls = {{Control::Kind::Inputs},
                   Note("##lookAt", LookAtNote, false),
                   Note("##nowhereToLook", NowhereToLookNote, true),
                   Note("##nothingToRide", NothingToRideNote, true),
                   Note("##lights", LightsNote, true),
                   Note("##fieldObjects", FieldObjectsNote, true),
                   ResolutionChoice(),
                   {Control::Kind::Params}};
    ui.addItems = {{"Camera"}};
    return ui;
}

} // namespace gv::app::nodes

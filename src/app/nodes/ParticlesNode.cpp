// The Particles node on the canvas: the objects they come off, the fields that push them and say
// where they start, how many are alive, the shape they start in, then its sliders under headings.
// Its model side (settings, saving) is model/nodes/ParticlesNode.cpp.

#include "app/nodes/NodeUi.hpp"
#include "scene3d/Scene3d.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>
#include <string_view>

namespace gv::app::nodes {

namespace {

constexpr const char* kShapes[] = {"Point", "Box", "Sphere"}; // by EmitShape
constexpr const char* kPushModes[] = {"Downhill", "Swirl"};   // by PushMode

constexpr SliderHeading kHeadings[] = {
    {"flow", "##emit", [](const model::Node&, NodeContext&) -> std::string { return "Start"; }},
    {"life", "##life", [](const model::Node&, NodeContext&) -> std::string { return "Life"; }},
    {"startSize", "##look",
     [](const model::Node&, NodeContext&) -> std::string { return "Over their life"; }},
    {"gravity", "##forces",
     [](const model::Node&, NodeContext&) -> std::string { return "Forces"; }},
    {"pushAmount", "##push",
     [](const model::Node&, NodeContext&) -> std::string { return "Push"; }},
};

/// "12,345"
auto WithThousands(int count) -> std::string
{
    std::string digits = std::to_string(count);

    for (int at = static_cast<int>(digits.size()) - 3; at > 0; at -= 3)
        digits.insert(static_cast<size_t>(at), ",");

    return digits;
}

auto AliveText(const model::Node& node, NodeContext& context) -> std::string
{
    const auto alive = context.ParticlesAlive(node);
    if (!alive)
        return "Not playing";

    if (*alive == scene3d::kNoParticleCanStart)
        return "None can start: Where is 0 there";

    // With a wire moving the most, the slider doesn't say what it is now.
    const int mostParam = model::ParamIndex(node, "mostAtOnce");
    const bool wired =
        context.SceneGraph().WireInto(node.id, model::ParamInput(node, mostParam)) != nullptr;
    const float most = model::ParamsOf<model::ParticlesParams>(node).mostAtOnce;
    const bool full = !wired && *alive >= static_cast<int>(std::lround(most));

    return WithThousands(*alive) + (full ? " alive: the most at once" : " alive");
}

auto AliveCount() -> Control
{
    Control alive;
    alive.kind = Control::Kind::Text;
    alive.id = "##alive";
    alive.text = AliveText;
    return alive;
}

auto ShapeChoice() -> Control
{
    Control shape;
    shape.kind = Control::Kind::Choice;
    shape.id = "##shape";
    shape.options = kShapes;
    shape.radio = true;
    shape.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<model::ParticlesParams>(node).shape);
    };
    shape.set = [](model::Node& node, double value) {
        const int chosen = std::clamp(static_cast<int>(value), 0, 2);
        model::ParamsOf<model::ParticlesParams>(node).shape = static_cast<model::EmitShape>(chosen);
    };
    shape.undo = "Change Starting Shape";
    shape.tooltip = "Where they start: all at one place, or anywhere inside a box or a sphere.";
    return shape;
}

auto IsPushed(const model::Node& node) -> bool
{
    return model::ParamsOf<model::ParticlesParams>(node).isPushed;
}

/// Which way the field in Push moves them.
auto PushModeChoice() -> Control
{
    Control mode;
    mode.kind = Control::Kind::Choice;
    mode.id = "##pushMode";
    mode.options = kPushModes;
    mode.radio = true;
    mode.get = [](const model::Node& node) {
        return static_cast<double>(model::ParamsOf<model::ParticlesParams>(node).pushMode);
    };
    mode.set = [](model::Node& node, double value) {
        model::ParamsOf<model::ParticlesParams>(node).pushMode =
            value < 0.5 ? model::PushMode::Downhill : model::PushMode::Swirl;
    };
    mode.visible = IsPushed;
    mode.undo = "Change Push";
    mode.tooltip = "Downhill gathers them where the field is low: with the distance to a shape in "
                   "Push, round that shape. Swirl carries them round and round without bunching "
                   "up, like smoke: use Noise into Octaves.";
    return mode;
}

auto ParticlesInputs(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{model::kEmitFromInput, {}, model::PortKind::Scene3D, "Emit from"},
            {model::kPushInput, {}, model::PortKind::Field, "Push"},
            {model::kWhereInput, {}, model::PortKind::Field, "Where"}};
}

auto AllControls() -> std::vector<Control>
{
    std::vector<Control> controls{{Control::Kind::Inputs}, AliveCount(), ShapeChoice()};
    AddSlidersUnderHeadings(controls, model::NodeType::Particles, kHeadings);

    const auto pushHeading = std::ranges::find_if(
        controls, [](const Control& control) { return std::string_view(control.id) == "##push"; });
    pushHeading->visible = IsPushed;
    controls.insert(std::next(pushHeading), PushModeChoice());
    return controls;
}

/// True for the rows that say where the starting shape is and how big.
auto IsAboutTheShape(const model::Node& node, const Control& control) -> bool
{
    if (control.param < 0)
        return std::string_view(control.id) == "##shape";

    const std::string_view name = model::ParamsFor(node)[static_cast<size_t>(control.param)].name;
    return name.starts_with("position") || name == "sizeX" || name == "sizeY" || name == "sizeZ";
}

/// All of them, without the starting shape's while they come off an object instead. One with a wire
/// stays, so the wire has a pin.
auto ControlsInUse(const model::Node& node, NodeContext& context) -> std::vector<Control>
{
    std::vector<Control> controls = AllControls();
    const model::Graph& graph = context.SceneGraph();
    if (graph.WireInto(node.id, model::kEmitFromInput) == nullptr)
        return controls;

    std::erase_if(controls, [&](const Control& control) {
        const bool isWired =
            control.param >= 0 &&
            graph.WireInto(node.id, model::ParamInput(node, control.param)) != nullptr;
        return IsAboutTheShape(node, control) && !isWired;
    });
    return controls;
}

} // namespace

auto ParticlesUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Particles;
    ui.width = 220.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = ParticlesInputs;
    ui.controls = AllControls();
    ui.controlsFor = ControlsInUse;
    ui.addItems = {{"Particles"}};
    return ui;
}

} // namespace gv::app::nodes

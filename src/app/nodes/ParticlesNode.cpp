// The Particles node on the canvas: the objects they come off, how many are alive, the shape they
// start in, then its sliders under headings. Its model side (settings, saving) is
// model/nodes/ParticlesNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include <algorithm>
#include <cmath>
#include <string_view>

namespace gv::app::nodes {

namespace {

constexpr const char* kShapes[] = {"Point", "Box", "Sphere"}; // by EmitShape

/// A heading over the sliders from `firstParam` on.
struct Heading {
    std::string_view firstParam;
    const char* id;
    std::string (*text)(const model::Node&, NodeContext&);
};

constexpr Heading kHeadings[] = {
    {"flow", "##emit", [](const model::Node&, NodeContext&) -> std::string { return "Start"; }},
    {"life", "##life", [](const model::Node&, NodeContext&) -> std::string { return "Life"; }},
    {"startSize", "##look",
     [](const model::Node&, NodeContext&) -> std::string { return "Over their life"; }},
    {"gravity", "##forces",
     [](const model::Node&, NodeContext&) -> std::string { return "Forces"; }},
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

/// Every slider, in the order of its params, with the headings between them.
void AddSliders(std::vector<Control>& controls)
{
    const auto params = model::Def(model::NodeType::Particles).params;

    for (int param = 0; param < static_cast<int>(params.size()); ++param)
    {
        const std::string_view name = params[static_cast<size_t>(param)].name;
        const auto* heading = std::ranges::find(kHeadings, name, &Heading::firstParam);

        if (heading != std::end(kHeadings))
        {
            Control text;
            text.kind = Control::Kind::Text;
            text.id = heading->id;
            text.text = heading->text;
            controls.push_back(text);
        }

        controls.push_back(ParamRow(param));
    }
}

auto EmitFromInput(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{model::kEmitFromInput,
             {},
             model::PortKind::Scene3D,
             "Emit from",
             false,
             "A 3D object they come off, all over its surface: a Box, a Sphere, or several from "
             "Join objects. Wire it into the Camera too, to see it."}};
}

auto AllControls() -> std::vector<Control>
{
    std::vector<Control> controls{{Control::Kind::Inputs}, AliveCount(), ShapeChoice()};
    AddSliders(controls);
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
    ui.inputs = EmitFromInput;
    ui.controls = AllControls();
    ui.controlsFor = ControlsInUse;
    ui.addItems = {{"Particles", nullptr,
                    "Glowing dots that stream from a place or off a 3D object, or burst on the "
                    "beat, drift with wind and turbulence, and fade: embers, sparks, dust. Wire it "
                    "into a Camera."}};
    return ui;
}

} // namespace gv::app::nodes

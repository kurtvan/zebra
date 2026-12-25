// The Material node on the canvas: its object input, its sliders and its place in the Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

auto MaterialInputs(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{.input = 0,
             .kind = model::PortKind::Scene3D,
             .label = "Object",
             .tooltip = "The 3D object to paint, or several from Join objects: all of them are "
                        "painted, but for those with a Material of their own. The Material nearest "
                        "an object wins. Particles keep their own colours."}};
}

} // namespace

auto MaterialUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Material;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = MaterialInputs;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Material", nullptr,
                    "Paints a 3D object, or several from Join objects: its colour, its glow, and "
                    "whether lights fall on it. The Material nearest an object wins. Particles keep "
                    "their own colours."}};
    return ui;
}

} // namespace gv::app::nodes

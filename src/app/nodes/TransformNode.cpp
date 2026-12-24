// The Transform node on the canvas: its object input, its sliders and its place in the Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto TransformUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Transform;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) -> std::vector<InputSpec> {
        return {{0,
                 {},
                 model::PortKind::Scene3D,
                 "Object",
                 false,
                 "The 3D object to place: a Box, a Light, another Transform, or several from Join "
                 "objects."}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Transform", nullptr,
                    "Moves, rotates and scales a 3D object, or several from Join objects as one. "
                    "For a field, use Move, Rotate or Scale in Fields."}};
    return ui;
}

} // namespace gv::app::nodes

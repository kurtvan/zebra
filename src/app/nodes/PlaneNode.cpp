// The Plane node on the canvas: its sliders and its place in the Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto PlaneUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Plane;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Plane"}};
    return ui;
}

} // namespace gv::app::nodes

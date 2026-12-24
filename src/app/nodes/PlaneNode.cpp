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
    ui.addItems = {
        {"Plane", nullptr, "A flat sheet, like a floor: a 3D object. Wire it into a Camera."}};
    return ui;
}

} // namespace gv::app::nodes

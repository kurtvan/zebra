// The Sphere node on the canvas: its sliders and its place in the Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto SphereUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Sphere;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Sphere", nullptr, "A ball: a 3D object. Wire it into a Camera."}};
    return ui;
}

} // namespace gv::app::nodes

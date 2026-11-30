#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto CameraUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Camera;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Camera", nullptr, "Travels forever along a winding path over the ground. Wire it into a 3D View's Camera."}};
    return ui;
}

} // namespace gv::app::nodes

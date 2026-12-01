#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto BoxUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Box;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Box", nullptr, "A box: a 3D shape. Wire it into a Camera's Shape."}};
    return ui;
}

} // namespace gv::app::nodes

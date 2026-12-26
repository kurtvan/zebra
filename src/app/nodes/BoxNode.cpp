#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto BoxUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Box;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Box"}};
    return ui;
}

} // namespace gv::app::nodes

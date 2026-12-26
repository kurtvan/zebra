// The Field ground node on the canvas: its Height input, how tall it is, and its colours by height and slope.
// Its model side (ports, params, saving) is model/nodes/FieldGroundNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto FieldGroundUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldGround;
    ui.width = 220.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{{0, {}, model::PortKind::Field, "Height"}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Field ground"}};
    return ui;
}

} // namespace gv::app::nodes

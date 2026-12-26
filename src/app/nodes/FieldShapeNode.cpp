// The Field shape node on the canvas: its Field input and level. Its model side (ports, params,
// saving) is model/nodes/FieldShapeNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto FieldShapeUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldShape;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{{0, {}, model::PortKind::Field, "Field"}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Field shape"}};
    return ui;
}

} // namespace gv::app::nodes

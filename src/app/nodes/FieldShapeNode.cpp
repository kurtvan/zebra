// The Field shape node on the canvas: its Field input and level. Its model side (ports, params,
// saving) is model/nodes/FieldShapeNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

constexpr const char* kFieldTooltip =
    "A 3D field that is lower inside the shape than outside it, such as Length of x, y and z: the "
    "distance from the centre, which makes a ball.";

constexpr const char* kAddTooltip =
    "A solid shape made by a field: a 3D object that fills the space where the field is below a "
    "level. Wire it into a Camera. A Material gives it its colour, but no picture, glow or Unlit.";

} // namespace

auto FieldShapeUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldShape;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{
            {0, {}, model::PortKind::Field, "Field", false, kFieldTooltip}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Field shape", nullptr, kAddTooltip}};
    return ui;
}

} // namespace gv::app::nodes

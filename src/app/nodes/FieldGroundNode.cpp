// The Field ground node on the canvas: its Height input, how tall it is, and its colours by height and slope.
// Its model side (ports, params, saving) is model/nodes/FieldGroundNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

constexpr const char* kHeightTooltip =
    "The ground's height at each point: a 2D field, such as Noise into Octaves. Its x and y run "
    "across the ground.";

constexpr const char* kAddTooltip = "An endless ground as high as a field is at each point: a 3D "
                                    "object. Wire it into a Camera, with "
                                    "other objects standing on it. Its colours are its own: a "
                                    "Material doesn't change them.";

} // namespace

auto FieldGroundUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldGround;
    ui.width = 220.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{
            {0, {}, model::PortKind::Field, "Height", false, kHeightTooltip}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Field ground", nullptr, kAddTooltip}};
    return ui;
}

} // namespace gv::app::nodes

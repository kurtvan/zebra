// The Material node on the canvas: its object and picture inputs, its sliders and its place in the
// Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

auto MaterialInputs(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {
        {.input = model::kMaterialObjectInput, .kind = model::PortKind::Scene3D, .label = "Object"},
        {.input = model::kMaterialPictureInput, .label = "Picture"}};
}

} // namespace

auto MaterialUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Material;
    ui.width = 200.f;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = MaterialInputs;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Material"}};
    return ui;
}

} // namespace gv::app::nodes

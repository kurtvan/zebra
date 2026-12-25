// The Material node on the canvas: its object and picture inputs, its sliders and its place in the
// Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

auto MaterialInputs(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{.input = model::kMaterialObjectInput,
             .kind = model::PortKind::Scene3D,
             .label = "Object",
             .tooltip = "The 3D object to paint, or several from Join objects: all of them are "
                        "painted, but for those with a Material of their own. The Material nearest "
                        "an object wins. Particles keep their own colours."},
            {.input = model::kMaterialPictureInput,
             .label = "Picture",
             .tooltip = "Any picture to cover the object with: a preset, a video, a shader, an "
                        "effect, or what another Camera sees. The colour tints it, and shows where "
                        "the picture is see-through."}};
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
    ui.addItems = {{"Material", nullptr,
                    "Paints a 3D object, or several from Join objects: its colour, any picture on "
                    "it, its glow, and whether lights fall on it. The Material nearest an object wins. "
                    "Particles keep their own colours."}};
    return ui;
}

} // namespace gv::app::nodes

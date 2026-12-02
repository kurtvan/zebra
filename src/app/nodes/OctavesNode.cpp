// The Octaves node's canvas UI: one field input, then its sliders. Its model: model/nodes/OctavesNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto OctavesUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Octaves;
    ui.width = 170.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = [](const model::Node&, NodeContext&) {
        return std::vector<InputSpec>{{0, {}, model::PortKind::Field, "Input", false, "The field to layer: noise, shapes, anything."}};
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Octaves", nullptr,
                    "Adds the field wired in up again and again, each copy finer and fainter: fractal detail from any field."}};
    return ui;
}

} // namespace gv::app::nodes

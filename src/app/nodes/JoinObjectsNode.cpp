// The Join objects node on the canvas: its growing list of object inputs and its place in the Add menu.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto JoinObjectsUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::JoinObjects;
    ui.header = kHeader3D;
    ui.folder = AddFolder::Scene3D;
    ui.inputs = [](const model::Node& node, NodeContext&) {
        std::vector<InputSpec> inputs;

        for (int i = 0; i < model::ParamsOf<model::JoinObjectsParams>(node).slots; ++i)
            inputs.push_back(
                {i,
                 {},
                 model::PortKind::Scene3D,
                 "Object " + std::to_string(i + 1),
                 false,
                 "A 3D object to join to the others: a Box, a Light, or one from a Transform."});
        return inputs;
    };
    ui.controls = {{Control::Kind::Inputs}};
    ui.addItems = {{"Join objects", nullptr,
                    "Several 3D objects as one, so a Transform moves them all together."}};
    return ui;
}

} // namespace gv::app::nodes

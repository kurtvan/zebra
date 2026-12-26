// The field space node's canvas UI: its field input (and Offset's three), its settings, and one
// Add-menu
// entry per op. Its model: model/nodes/FieldSpaceNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/FieldSpaceNode.hpp"

namespace gv::app::nodes {

namespace {

using model::SpaceOp;

template<SpaceOp Op>
void Configure(model::Node& node)
{
    node.params = model::FieldSpaceDefaults(Op);
}

/// The field to look up, then (Offset) the fields that push each point.
auto FieldInputsOf(const model::Node& node, NodeContext&) -> std::vector<InputSpec>
{
    const SpaceOp op = model::ParamsOf<model::FieldSpaceParams>(node).op;
    const int count = model::SpaceFieldInputCount(op);
    const auto numbers = model::ParamsFor(node);

    std::vector<InputSpec> inputs{{0, {}, model::PortKind::Field, "Input"}};
    for (int i = 1; i < count; ++i)
    {
        inputs.push_back(
            {i, {}, model::PortKind::Field, numbers[static_cast<size_t>(i) - 1].label});
    }
    return inputs;
}

auto AddItemsOfOps() -> std::vector<AddItem>
{
    return {
        {"Move", Configure<SpaceOp::Move>},     {"Rotate", Configure<SpaceOp::Rotate>},
        {"Scale", Configure<SpaceOp::Scale>},   {"Offset by field", Configure<SpaceOp::Offset>},
        {"Repeat", Configure<SpaceOp::Repeat>}, {"Make periodic", Configure<SpaceOp::Periodic>},
        {"Polar", Configure<SpaceOp::Polar>},
    };
}

} // namespace

auto FieldSpaceUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldSpace;
    ui.width = 200.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = FieldInputsOf;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = AddItemsOfOps();
    return ui;
}

} // namespace gv::app::nodes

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

    std::vector<InputSpec> inputs{
        {0, {}, model::PortKind::Field, "Input", false, "The field to look up somewhere else."}};
    for (int i = 1; i < count; ++i)
    {
        inputs.push_back({i,
                          {},
                          model::PortKind::Field,
                          numbers[static_cast<size_t>(i) - 1].label,
                          false,
                          "A field: how far to push each point along this axis."});
    }
    return inputs;
}

auto AddItemsOfOps() -> std::vector<AddItem>
{
    return {
        {"Move", Configure<SpaceOp::Move>,
         "Slides the field wired in along x, y and z."},
        {"Rotate", Configure<SpaceOp::Rotate>,
         "Turns the field wired in, in degrees about each axis."},
        {"Scale", Configure<SpaceOp::Scale>,
         "Stretches the field wired in along x, y and z: 2 makes it twice as big."},
        {"Offset by field", Configure<SpaceOp::Offset>,
         "Pushes each point of the field along by other fields: warps it, like a ripple."},
        {"Repeat", Configure<SpaceOp::Repeat>,
         "Tiles the field wired in every x, y and z, optionally with every other copy mirrored."},
        {"Make periodic", Configure<SpaceOp::Periodic>,
         "Blends the field into itself so it joins up every x, y and z: noise that tiles."},
        {"Polar", Configure<SpaceOp::Polar>,
         "Looks the field up by angle and distance from the centre: stripes become rings or rays."},
    };
}

} // namespace

auto FieldSpaceUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldSpace;
    ui.width = 170.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = FieldInputsOf;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = AddItemsOfOps();
    return ui;
}

} // namespace gv::app::nodes

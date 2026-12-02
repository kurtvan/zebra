#include "app/nodes/NodeUi.hpp"

#include "model/nodes/FieldMathNode.hpp"

namespace gv::app::nodes {

namespace {

using model::FieldOp;

template <FieldOp Op>
void Configure(model::Node& node)
{
    node.params = model::FieldMathDefaults(Op);
}

} // namespace

auto FieldMathUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldMath;
    ui.width = 160.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = [](const model::Node& node, NodeContext&) {
        static const char* const kTwo[] = {"a", "b", "by"};
        const int count = model::FieldInputCount(model::ParamsOf<model::FieldMathParams>(node).op);
        std::vector<InputSpec> inputs;
        for (int i = 0; i < count; ++i)
            inputs.push_back({i, {}, model::PortKind::Field, count == 1 ? "Input" : kTwo[i], false, "A field: a number at every point in space."});
        return inputs;
    };
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {
        {"Add", Configure<FieldOp::Add>, "Adds two fields, point by point."},
        {"Subtract", Configure<FieldOp::Subtract>, "Takes field b away from field a, point by point."},
        {"Multiply", Configure<FieldOp::Multiply>, "Multiplies two fields, point by point: a mask times a pattern."},
        {"Mix", Configure<FieldOp::Mix>, "From field a to field b, by a third field: a at 0, b at 1."},
        {"Remap", Configure<FieldOp::Remap>, "Moves a field's numbers from one range onto another, in a straight line."},
        {"Clamp", Configure<FieldOp::Clamp>, "Keeps a field's numbers between a low and a high."},
        {"Smoothstep", Configure<FieldOp::Smoothstep>, "0 below low, 1 above high, and a smooth S between: soft edges."},
    };
    return ui;
}

} // namespace gv::app::nodes

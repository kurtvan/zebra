// The field maths node's canvas UI: its field inputs, named after its op's numbers, its settings,
// and one Add-menu entry per op. Its model: model/nodes/FieldMathNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include "model/nodes/FieldMathNode.hpp"

namespace gv::app::nodes {

namespace {

using model::FieldOp;

template<FieldOp Op>
void Configure(model::Node& node)
{
    node.params = model::FieldMathDefaults(Op);
}

/// One field input per number the op takes, named as its number is (a, b; x, y, z; Input).
auto FieldInputsOf(const model::Node& node, NodeContext&) -> std::vector<InputSpec>
{
    const FieldOp op = model::ParamsOf<model::FieldMathParams>(node).op;
    const int count = model::FieldInputCount(op);
    const auto numbers = model::ParamsFor(node);

    std::vector<InputSpec> inputs;
    for (int i = 0; i < count && i < static_cast<int>(numbers.size()); ++i)
    {
        const char* label = numbers[static_cast<size_t>(i)].label;
        inputs.push_back({i, {}, model::PortKind::Field, label});
    }
    return inputs;
}

/// Add, Subtract, Multiply, Mix, Remap, Clamp and Smoothstep.
auto ArithmeticItems() -> std::vector<AddItem>
{
    return {
        {"Add", Configure<FieldOp::Add>},
        {"Subtract", Configure<FieldOp::Subtract>},
        {"Multiply", Configure<FieldOp::Multiply>},
        {"Mix", Configure<FieldOp::Mix>},
        {"Remap", Configure<FieldOp::Remap>},
        {"Clamp", Configure<FieldOp::Clamp>},
        {"Smoothstep", Configure<FieldOp::Smoothstep>},
    };
}

/// Abs, Sign, Floor, Fract, Mod, Step, Min, Max and their smooth forms.
auto ShapingItems() -> std::vector<AddItem>
{
    return {
        {"Abs", Configure<FieldOp::Abs>},
        {"Sign", Configure<FieldOp::Sign>},
        {"Floor", Configure<FieldOp::Floor>},
        {"Fract", Configure<FieldOp::Fract>},
        {"Mod", Configure<FieldOp::Mod>},
        {"Step", Configure<FieldOp::Step>},
        {"Min", Configure<FieldOp::Min>},
        {"Max", Configure<FieldOp::Max>},
        {"Smooth min", Configure<FieldOp::SmoothMin>},
        {"Smooth max", Configure<FieldOp::SmoothMax>},
    };
}

/// Pow, Exp, Log, Sqrt, Sin, Cos, Atan2 and Length.
auto FunctionItems() -> std::vector<AddItem>
{
    return {
        {"Pow", Configure<FieldOp::Pow>},     {"Exp", Configure<FieldOp::Exp>},
        {"Log", Configure<FieldOp::Log>},     {"Sqrt", Configure<FieldOp::Sqrt>},
        {"Sin", Configure<FieldOp::Sin>},     {"Cos", Configure<FieldOp::Cos>},
        {"Atan2", Configure<FieldOp::Atan2>}, {"Length", Configure<FieldOp::Length>},
    };
}

auto AddItemsOfOps() -> std::vector<AddItem>
{
    std::vector<AddItem> items = ArithmeticItems();
    for (const auto& group : {ShapingItems(), FunctionItems()})
        items.insert(items.end(), group.begin(), group.end());
    return items;
}

} // namespace

auto FieldMathUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::FieldMath;
    ui.width = 180.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = FieldInputsOf;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = AddItemsOfOps();
    return ui;
}

} // namespace gv::app::nodes

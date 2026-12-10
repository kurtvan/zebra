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
        inputs.push_back({i,
                          {},
                          model::PortKind::Field,
                          label,
                          false,
                          "A field: a number at every point in space."});
    }
    return inputs;
}

/// Add, Subtract, Multiply, Mix, Remap, Clamp and Smoothstep.
auto ArithmeticItems() -> std::vector<AddItem>
{
    return {
        {"Add", Configure<FieldOp::Add>, "Adds two fields, point by point."},
        {"Subtract", Configure<FieldOp::Subtract>,
         "Takes field b away from field a, point by point."},
        {"Multiply", Configure<FieldOp::Multiply>,
         "Multiplies two fields, point by point: a mask times a pattern."},
        {"Mix", Configure<FieldOp::Mix>,
         "From field a to field b, by a third field: a at 0, b at 1."},
        {"Remap", Configure<FieldOp::Remap>,
         "Moves a field's numbers from one range onto another, in a straight line."},
        {"Clamp", Configure<FieldOp::Clamp>, "Keeps a field's numbers between a low and a high."},
        {"Smoothstep", Configure<FieldOp::Smoothstep>,
         "0 below low, 1 above high, and a smooth S between: soft edges."},
    };
}

/// Abs, Sign, Floor, Fract, Mod, Step, Min, Max and their smooth forms.
auto ShapingItems() -> std::vector<AddItem>
{
    return {
        {"Abs", Configure<FieldOp::Abs>,
         "Drops the sign: negative numbers become positive. 1 - Abs makes ridges."},
        {"Sign", Configure<FieldOp::Sign>,
         "-1 where the field is negative, 1 where positive, 0 at 0."},
        {"Floor", Configure<FieldOp::Floor>,
         "Rounds down to a whole number: flat steps, like terraces."},
        {"Fract", Configure<FieldOp::Fract>, "What Floor takes off, 0 to 1: a ramp that repeats."},
        {"Mod", Configure<FieldOp::Mod>, "Wraps field a round every b: 0 up to b, then 0 again."},
        {"Step", Configure<FieldOp::Step>, "0 below the edge, 1 from it up: a hard edge."},
        {"Min", Configure<FieldOp::Min>,
         "The lower of two fields at each point: two shapes joined."},
        {"Max", Configure<FieldOp::Max>,
         "The higher of two fields at each point: where two shapes overlap."},
        {"Smooth min", Configure<FieldOp::SmoothMin>,
         "Min, but blended softly where the fields are close: shapes that melt together."},
        {"Smooth max", Configure<FieldOp::SmoothMax>,
         "Max, but blended softly where the fields are close."},
    };
}

/// Pow, Exp, Log, Sqrt, Sin, Cos, Atan2 and Length.
auto FunctionItems() -> std::vector<AddItem>
{
    return {
        {"Pow", Configure<FieldOp::Pow>,
         "Field a (without its sign) to the power b: bends a curve."},
        {"Exp", Configure<FieldOp::Exp>, "e to the power of the field: grows faster and faster."},
        {"Log", Configure<FieldOp::Log>, "The natural log of the field: grows slower and slower."},
        {"Sqrt", Configure<FieldOp::Sqrt>, "The square root of the field (0 where it's below 0)."},
        {"Sin", Configure<FieldOp::Sin>,
         "The sine of the field, in radians: waves between -1 and 1."},
        {"Cos", Configure<FieldOp::Cos>,
         "The cosine of the field, in radians: Sin a quarter turn on."},
        {"Atan2", Configure<FieldOp::Atan2>,
         "The angle of the point (x, y), from -pi to pi: goes round."},
        {"Length", Configure<FieldOp::Length>,
         "The length of (x, y, z). With Position x and y wired in: the distance from the centre."},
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
    ui.width = 160.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = FieldInputsOf;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = AddItemsOfOps();
    return ui;
}

} // namespace gv::app::nodes

// The Expression node's canvas UI: its formula box, its three field inputs and their numbers. Its model
// side (ports, params, saving) is model/nodes/ExpressionNode.cpp.

#include "app/nodes/NodeUi.hpp"

#include <imgui.h>
#include <imgui_stdlib.h>

#include <string>

namespace gv::app::nodes {

namespace {

/// The formula as a line of text to type in; each keystroke is an edit that joins the one before.
void DrawFormula(const model::Node& node, NodeContext& context)
{
    std::string formula = model::ParamsOf<model::ExpressionParams>(node).formula;

    ImGui::SetNextItemWidth(context.width); // -1 would mean "to the edge", and a node has none
    const bool typed = ImGui::InputTextWithHint("##formula", "sin(x * a) + b", &formula);
    if (typed)
    {
        context.Edit(node, "Change Expression", "formula", [formula](model::Node& n) {
            model::ParamsOf<model::ExpressionParams>(n).formula = formula;
        });
    }
    context.EndEditIfReleased();
    context.Tooltip("The formula, worked out at every point. It can use x, y, z, a, b, c, numbers, "
                    "+ - * / ^, and sin, abs, min, mix and more.");
}

auto FieldInputsOf(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{0, {}, model::PortKind::Field, "a"},
            {1, {}, model::PortKind::Field, "b"},
            {2, {}, model::PortKind::Field, "c"}};
}

} // namespace

auto ExpressionUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Expression;
    ui.width = 210.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.inputs = FieldInputsOf;

    Control formula;
    formula.kind = Control::Kind::Custom;
    formula.id = "##formula-row";
    formula.draw = DrawFormula;
    ui.controls = {formula, {Control::Kind::Inputs}, {Control::Kind::Params}};

    ui.addItems = {{"Expression"}};
    return ui;
}

} // namespace gv::app::nodes

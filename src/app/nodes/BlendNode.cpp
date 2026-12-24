// The Blend node on the canvas: its two picture inputs, the mode's dropdown and the amount's slider
// (both params, so each can be wired). What it does: model/nodes/BlendNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

auto BlendInputs(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {
        {.input = 0, .label = "A", .tooltip = "The picture underneath."},
        {.input = 1,
         .label = "B",
         .tooltip = "The picture blended onto A. Where B is see-through, A shows."},
    };
}

} // namespace

auto BlendUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Blend;
    ui.width = 200.f;
    ui.folder = AddFolder::Effects;
    ui.inputs = BlendInputs;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Blend", nullptr,
                    "Two pictures made into one: crossfade between them, or put one over the other "
                    "with Screen, Add, Multiply and more."}};
    return ui;
}

} // namespace gv::app::nodes

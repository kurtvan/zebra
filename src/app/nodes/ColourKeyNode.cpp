// The Colour key node on the canvas: its picture input, its range sliders and Invert checkbox
// (all params, so each can be wired). What it does: model/nodes/ColourKeyNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto ColourKeyUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::ColourKey;
    ui.folder = AddFolder::Effects;
    ui.inputLabel = "Video";
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Colour key"}};
    return ui;
}

} // namespace gv::app::nodes

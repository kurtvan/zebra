// The Invert node on the canvas: its picture input and Amount slider. What it does:
// model/nodes/InvertNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto InvertUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Invert;
    ui.folder = AddFolder::Effects;
    ui.inputLabel = "Video";
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Invert"}};
    return ui;
}

} // namespace gv::app::nodes

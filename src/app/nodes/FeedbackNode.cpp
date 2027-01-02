// The Feedback node on the canvas: its picture input. What it does: model/nodes/FeedbackNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto FeedbackUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Feedback;
    ui.folder = AddFolder::Effects;
    ui.inputLabel = "Picture";
    ui.controls = {{Control::Kind::Inputs}};
    ui.addItems = {{"Feedback"}};
    return ui;
}

} // namespace gv::app::nodes

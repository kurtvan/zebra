// The Push picture node on the canvas: its picture and field inputs, then its sliders. What they
// do: model/nodes/PushPictureNode.cpp.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

auto PictureAndFields(const model::Node&, NodeContext&) -> std::vector<InputSpec>
{
    return {{.input = 0, .label = "Picture"},
            {model::kPushSidewaysInput, {}, model::PortKind::Field, "Sideways"},
            {model::kPushUpInput, {}, model::PortKind::Field, "Up"}};
}

} // namespace

auto PushPictureUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::PushPicture;
    ui.width = 240.f;
    ui.folder = AddFolder::Effects;
    ui.inputs = PictureAndFields;
    ui.controls = {{Control::Kind::Inputs}, {Control::Kind::Params}};
    ui.addItems = {{"Push picture"}};
    return ui;
}

} // namespace gv::app::nodes

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto ConstantUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Constant;
    ui.width = 140.f;
    ui.header = kHeaderField;
    ui.folder = AddFolder::Fields;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Constant", nullptr, "A field with the same number at every point. Wire an LFO into it to move a whole field."}};
    return ui;
}

} // namespace gv::app::nodes

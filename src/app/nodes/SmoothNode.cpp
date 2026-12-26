// The Smooth node on the canvas: its sliders and the number it gives now.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto SmoothUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Smooth;
    ui.width = 170.f;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Signals;

    ui.controls = {{Control::Kind::Params},
                   NumberNowControl("Where the number is now, on its way to the input.")};
    ui.addItems = {{"Smooth"}};
    return ui;
}

} // namespace gv::app::nodes

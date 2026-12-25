// The Text node on the canvas. Its model is model/nodes/TextNode.cpp; the engine draws it
// (engine/TextPicture).

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

auto TextUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Text;
    ui.width = 240.f;
    ui.header = &Theme::nodeTitleVideo;
    ui.folder = AddFolder::Video;
    ui.controls = {{Control::Kind::Params}};
    ui.addItems = {{"Text", nullptr,
                    "Lines of text as a picture, see-through around the letters, for the Viewport, "
                    "effects or on top of a preset."}};
    return ui;
}

} // namespace gv::app::nodes

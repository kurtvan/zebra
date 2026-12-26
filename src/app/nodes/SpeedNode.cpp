// The Speed node on the canvas: its sliders and the number it gives now.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

namespace {

/// The node's settings, the Speed slider on a logarithmic track: finest around 0, where a wire
/// still moves it evenly.
auto SpeedControls(const model::Node& node, NodeContext&) -> std::vector<Control>
{
    Control speed = ParamSlider(node, model::ParamIndex(node, "speed"));
    speed.logarithmic = true;

    return {speed, ParamRow(model::ParamIndex(node, "atEnd")),
            ParamRow(model::ParamIndex(node, "startAgain")),
            NumberNowControl("Where it has got to.")};
}

} // namespace

auto SpeedUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Speed;
    ui.width = 265.f; // so "There and back" fits beside its label
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Signals;
    ui.controlsFor = SpeedControls;
    ui.addItems = {{"Speed"}};

    return ui;
}

} // namespace gv::app::nodes

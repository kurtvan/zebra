// The Smooth node on the canvas: its sliders and the number it gives now.

#include "app/nodes/NodeUi.hpp"

#include "app/WireLook.hpp"

namespace gv::app::nodes {

namespace {

void DrawGlidingNumber(const model::Node& node, NodeContext& context)
{
    const auto signals = context.Signals();
    const auto found = signals.find(node.id);
    const float value = found != signals.end() ? found->second : 0.f;

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kNumberWire, "now %.2f", value);
}

} // namespace

auto SmoothUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Smooth;
    ui.width = 170.f;
    ui.header = &Theme::nodeTitleNumber;
    ui.folder = AddFolder::Signals;

    Control now;
    now.kind = Control::Kind::Custom;
    now.id = "##now";
    now.draw = DrawGlidingNumber;
    now.tooltip = "Where the number is now, on its way to the input.";

    ui.controls = {{Control::Kind::Params}, now};
    ui.addItems = {{"Smooth"}};
    return ui;
}

} // namespace gv::app::nodes

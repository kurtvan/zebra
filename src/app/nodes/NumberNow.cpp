// The line that says which number a Number node gives now. Smooth and Speed have one (see
// app/nodes/NodeUi.hpp).

#include "app/WireLook.hpp"
#include "app/nodes/NodeUi.hpp"

namespace gv::app {

namespace {

void DrawNumberNow(const model::Node& node, NodeContext& context)
{
    const auto signals = context.Signals();
    const auto found = signals.find(node.id);
    const float value = found != signals.end() ? found->second : 0.f;

    ImGui::AlignTextToFramePadding();
    ImGui::TextColored(kNumberWire, "now %.2f", value);
}

} // namespace

auto NumberNowControl(const char* tooltip) -> Control
{
    Control now;
    now.kind = Control::Kind::Custom;
    now.id = "##now";
    now.draw = DrawNumberNow;
    now.tooltip = tooltip;

    return now;
}

} // namespace gv::app

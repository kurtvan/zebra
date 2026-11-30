#include "app/nodes/NodeUi.hpp"

#include "app/Widgets.hpp"
#include "app/WireLook.hpp"

namespace gv::app::nodes {

namespace {

/// Whether the node is on now: a lit dot and "on 1", or a dim one and "off 0".
void DrawState(const model::Node& node, NodeContext& context)
{
    const auto signals = context.Signals();
    const auto it = signals.find(node.id);
    const bool on = it != signals.end() && it->second >= 0.5f;
    const float radius = 5.f;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float height = ImGui::GetFrameHeight();
    const ImVec2 centre(at.x + radius + 1.f, at.y + height * 0.5f);
    ImGui::GetWindowDrawList()->AddCircleFilled(centre, radius, ImGui::GetColorU32(on ? kNumberWire : kDim));
    ImGui::Dummy(ImVec2(2.f * radius + 2.f, height));
    ImGui::SameLine();
    ImGui::AlignTextToFramePadding();
    if (on)
        ImGui::TextColored(kNumberWire, "on = 1");
    else
        ImGui::TextDisabled("off = 0");
}

} // namespace

auto ThresholdUi() -> NodeUi
{
    NodeUi ui;
    ui.type = model::NodeType::Threshold;
    ui.width = 170.f;
    ui.header = ImVec4(0.55f, 0.32f, 0.14f, 0.60f);
    ui.folder = AddFolder::Signals;

    Control state;
    state.kind = Control::Kind::Custom;
    state.id = "##state";
    state.draw = DrawState;
    state.tooltip = "On (1) or off (0) now. Wire it into a checkbox, a choice, a shader's event or any setting.";

    ui.controls = {{Control::Kind::Params}, state};
    ui.addItems = {{"Threshold", nullptr,
                    "Turns a number into on or off: on when it goes above the level, off when it falls back below. Use it to switch a checkbox "
                    "with the music."}};
    return ui;
}

} // namespace gv::app::nodes

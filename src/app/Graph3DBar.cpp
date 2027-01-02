// The buttons of the 3D graph's bar. See Graph3DBar.hpp.

#include "app/Graph3DBar.hpp"

#include "app/GraphHelp.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <string>

namespace gv::app {

namespace {

auto HelpFor(graphview::PickedAct act) -> const HelpText&
{
    switch (act)
    {
        case graphview::PickedAct::Delete:
            return help::kDeleteSelected;
        case graphview::PickedAct::Duplicate:
            return help::kDuplicateSelected;
        case graphview::PickedAct::Group:
            return help::kGroupNodes;
        case graphview::PickedAct::Ungroup:
            return help::kUngroupNodes;
        case graphview::PickedAct::Arrange:
            return help::kArrangeSelected;
        case graphview::PickedAct::Collapse:
            return help::kCollapseNode;
        case graphview::PickedAct::Expand:
            return help::kExpandNode;
        case graphview::PickedAct::ShowPreview:
            return help::kShowPreview;
        case graphview::PickedAct::TurnEnds:
            return help::kTurnWireEnds;
        case graphview::PickedAct::HidePreview:
            break;
    }
    return help::kHidePreview;
}

} // namespace

auto DrawBarButtons(const std::vector<graphview::PickedAct>& acts)
    -> std::optional<graphview::PickedAct>
{
    std::optional<graphview::PickedAct> pressed;
    ImGui::PushItemFlag(ImGuiItemFlags_NoNav, true); // else Return would press the last one again
    for (const graphview::PickedAct act : acts)
    {
        if (act != acts.front())
            ImGui::SameLine();
        if (ImGui::Button(std::string(HelpFor(act).name).c_str()))
            pressed = act;
        ExplainItem(HelpFor(act));
    }
    ImGui::PopItemFlag();
    return pressed;
}

} // namespace gv::app

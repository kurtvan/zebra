// Help for things on the node canvas (see CanvasHelp.hpp).

#include "app/CanvasHelp.hpp"

#include <imgui_node_editor.h>

namespace ed = ax::NodeEditor;

namespace gv::app {

void ExplainCanvasArea(const HelpText& help, ImVec2 min, ImVec2 max)
{
    ExplainArea(help, ed::CanvasToScreen(min), ed::CanvasToScreen(max));
}

void ExplainCanvasItem(const HelpText& help)
{
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        return;

    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();

    if (ed::IsSuspended()) // a popup's items are measured on the screen already
        ExplainArea(help, min, max);
    else
        ExplainCanvasArea(help, min, max);
}

} // namespace gv::app

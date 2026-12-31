// Measures what Dear ImGui draws. See OffScreen.hpp.

#include "app/OffScreen.hpp"

#include <imgui_internal.h>

namespace gv::app {

auto MeasureOffScreen(const std::function<void()>& draw) -> ImVec2
{
    // Far right, not left: words with an end to wrap at left of the window wouldn't wrap.
    constexpr ImVec2 kNowhere{100000.f, 100000.f};
    ImGuiWindowTempData& layout = ImGui::GetCurrentWindow()->DC;
    const ImVec2 cursor = layout.CursorPos;
    const ImVec2 farthest = layout.CursorMaxPos;
    const bool isSetPos = layout.IsSetPos;

    ImGui::PushClipRect(kNowhere, kNowhere, false);
    ImGui::PushItemFlag(ImGuiItemFlags_Disabled | ImGuiItemFlags_NoNav, true);
    ImGui::PushID("measured");
    ImGui::SetCursorScreenPos(kNowhere);
    ImGui::BeginGroup();
    draw();
    ImGui::EndGroup();
    const ImVec2 size = ImGui::GetItemRectSize();
    ImGui::PopID();
    ImGui::PopItemFlag();
    ImGui::PopClipRect();

    layout.CursorPos = cursor;
    layout.CursorMaxPos = farthest; // else the window would scroll to there
    layout.IsSetPos = isSetPos;     // else Dear ImGui waits for something to be put there
    return size;
}

} // namespace gv::app

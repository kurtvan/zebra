#pragma once

#include <imgui.h>
#include <imgui_internal.h>

namespace gv::app {

/// For a layout saved before `window` existed: docks it where `old`, the window it replaces, was. Call it once
/// the saved layout is loaded, before `window` is first submitted. Returns true if it placed it.
inline auto DockInPlaceOf(const char* window, const char* old) -> bool
{
    if (ImGui::FindWindowSettingsByID(ImHashStr(window)) != nullptr)
        return false; // the layout already places it
    const ImGuiWindowSettings* settings = ImGui::FindWindowSettingsByID(ImHashStr(old));
    if (settings == nullptr || settings->DockId == 0)
        return false;
    ImGui::DockBuilderDockWindow(window, settings->DockId);
    return true;
}

} // namespace gv::app

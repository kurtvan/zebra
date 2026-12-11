#pragma once

// Keeping saved editor layouts working as panes come and go: a new or merged pane takes the place
// of the one it replaces. Shell::BuildDefaultLayout calls these once a saved layout is loaded.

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

/// For a layout saved while `retired`, a window that's gone, was docked: moves `window` into its
/// place, saved or not, and forgets where `retired` was, so this happens once and the user can move
/// `window` again. Its old place is left empty, and ImGui gives that room to its neighbours. Call
/// it once the saved layout is loaded, before `window` is first submitted. Returns true if it moved
/// it.
inline auto TakeRetiredWindowsPlace(const char* window, const char* retired) -> bool
{
    ImGuiWindowSettings* settings = ImGui::FindWindowSettingsByID(ImHashStr(retired));

    if (settings == nullptr || settings->DockId == 0)
        return false;

    const ImGuiID place = settings->DockId;
    settings->DockId = 0;

    ImGui::DockBuilderDockWindow(window, place);
    return true;
}

} // namespace gv::app

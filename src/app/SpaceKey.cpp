// Playing with Space, or moving the 3D graph's view. See SpaceKey.hpp.

#include "app/SpaceKey.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <utility>

namespace gv::app {

auto SpaceKey::PlaysNow(const Now& now) -> bool
{
    if (now.isTyping)
    {
        m_isWaiting = false;
        return false;
    }
    if (now.isPressed)
    {
        m_isWaiting = now.isOverGraph;
        return !now.isOverGraph;
    }

    const bool wasWaiting =
        std::exchange(m_isWaiting, now.isDown && !now.isMouseDown && m_isWaiting);
    return now.isLetGo && !now.isMouseDown && wasWaiting;
}

auto SpaceKey::Read(bool isOverGraph) -> bool
{
    const bool isTyping = ImGui::GetIO().WantTextInput;

    // From the next frame on: Dear ImGui only presses a control with a Space that no one owns.
    if (!isTyping)
        ImGui::SetKeyOwner(ImGuiKey_Space, ImHashStr("TimelineSpace"));

    return PlaysNow({.isPressed = ImGui::IsKeyPressed(ImGuiKey_Space, false),
                     .isDown = ImGui::IsKeyDown(ImGuiKey_Space),
                     .isLetGo = ImGui::IsKeyReleased(ImGuiKey_Space),
                     .isTyping = isTyping,
                     .isMouseDown = ImGui::IsAnyMouseDown(),
                     .isOverGraph = isOverGraph});
}

} // namespace gv::app

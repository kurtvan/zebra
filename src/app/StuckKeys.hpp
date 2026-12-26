// Lets go of a Cmd, Ctrl, Option or Shift that SDL or ImGui still believes is held after macOS
// says it's up: both only learn of a release from a key event, which can go somewhere else.
// App::LetGoOfStuckKeys runs this once a frame. It only ever releases (test_stuck_keys.cpp).

#pragma once

#include <SDL_keyboard.h>
#include <imgui.h>

namespace gv::app {

/// The modifiers macOS says are held, from [NSEvent modifierFlags], as an SDL_Keymod mask with
/// both sides of each: only the modifier matters, not which key. The numbers are IOKit's NX_ masks.
inline auto ReadHeldModifiers(unsigned long flags) -> int
{
    int held = 0;
    if ((flags & 0x20000) != 0)
        held |= KMOD_SHIFT;
    if ((flags & 0x40000) != 0)
        held |= KMOD_CTRL;
    if ((flags & 0x80000) != 0)
        held |= KMOD_ALT;
    if ((flags & 0x100000) != 0)
        held |= KMOD_GUI;

    return held;
}

/// Picks the keys that are stuck: believed held, but up on macOS, at two checks running. macOS is
/// ahead of the event queue, so one check could catch a release that just hasn't arrived yet.
class StuckKeyWatch
{
public:
    /// `believed` and `held` are SDL_Keymod masks.
    auto FindStuckKeys(int believed, int held) -> int
    {
        const int upButBelieved = believed & ~held;
        const int stuck = upButBelieved & m_upAtLastCheck;
        m_upAtLastCheck = upButBelieved;
        return stuck;
    }

private:
    int m_upAtLastCheck{0};
};

/// The modifiers SDL or ImGui believes are held, as an SDL_Keymod mask.
inline auto ReadBelievedModifiers() -> int
{
    const ImGuiIO& io = ImGui::GetIO();
    // ImGui swaps Cmd and Ctrl on a Mac.
    const bool command = io.ConfigMacOSXBehaviors ? io.KeyCtrl : io.KeySuper;
    const bool control = io.ConfigMacOSXBehaviors ? io.KeySuper : io.KeyCtrl;

    int believed = SDL_GetModState() & (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT | KMOD_GUI);
    if (io.KeyShift)
        believed |= KMOD_SHIFT;
    if (control)
        believed |= KMOD_CTRL;
    if (io.KeyAlt)
        believed |= KMOD_ALT;
    if (command)
        believed |= KMOD_GUI;

    return believed;
}

/// Releases `keys` (an SDL_Keymod mask) in SDL, or its next key event would bring them back, and
/// in ImGui. ImGui drops a release of a key that's already up.
inline void LetGoOfKeys(int keys)
{
    if (keys == 0)
        return;

    SDL_SetModState(static_cast<SDL_Keymod>(SDL_GetModState() & ~keys));

    struct Modifier {
        int mask;
        ImGuiKey left, right, either;
    };
    constexpr Modifier kModifiers[] = {
        {KMOD_SHIFT, ImGuiKey_LeftShift, ImGuiKey_RightShift, ImGuiMod_Shift},
        {KMOD_CTRL, ImGuiKey_LeftCtrl, ImGuiKey_RightCtrl, ImGuiMod_Ctrl},
        {KMOD_ALT, ImGuiKey_LeftAlt, ImGuiKey_RightAlt, ImGuiMod_Alt},
        {KMOD_GUI, ImGuiKey_LeftSuper, ImGuiKey_RightSuper, ImGuiMod_Super},
    };

    ImGuiIO& io = ImGui::GetIO();
    for (const Modifier& modifier : kModifiers)
    {
        if ((keys & modifier.mask) == 0)
            continue;

        io.AddKeyEvent(modifier.left, false);
        io.AddKeyEvent(modifier.right, false);
        io.AddKeyEvent(modifier.either, false);
    }
}

} // namespace gv::app

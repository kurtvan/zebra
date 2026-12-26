// Lets go of a Cmd, Ctrl, Option or Shift that SDL or ImGui still believes is held after macOS
// says it's up: both only learn of a release from a key event, which can go somewhere else.
// App::LetGoOfStuckKeys runs this once a frame. It only ever releases (test_stuck_keys.cpp).

#pragma once

#include <SDL_keyboard.h>
#include <imgui.h>

namespace gv::app {

/// The modifier keys in an SDL_Keymod mask that macOS says are held, from [NSEvent modifierFlags].
/// The numbers are IOKit's NX_ masks. A key counts as held on either side when macOS doesn't say
/// which side it is, so nothing is let go in doubt.
inline auto ReadHeldModifiers(unsigned long flags) -> int
{
    struct Modifier {
        unsigned long either, left, right;
        int leftKey, rightKey;
    };
    constexpr Modifier kModifiers[] = {
        {0x20000, 0x02, 0x04, KMOD_LSHIFT, KMOD_RSHIFT},
        {0x40000, 0x01, 0x2000, KMOD_LCTRL, KMOD_RCTRL},
        {0x80000, 0x20, 0x40, KMOD_LALT, KMOD_RALT},
        {0x100000, 0x08, 0x10, KMOD_LGUI, KMOD_RGUI},
    };

    int held = 0;
    for (const Modifier& modifier : kModifiers)
    {
        if ((flags & modifier.either) == 0)
            continue;

        const bool sideUnknown = (flags & (modifier.left | modifier.right)) == 0;
        if (sideUnknown || (flags & modifier.left) != 0)
            held |= modifier.leftKey;
        if (sideUnknown || (flags & modifier.right) != 0)
            held |= modifier.rightKey;
    }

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

/// The modifiers SDL or ImGui believes are held, as an SDL_Keymod mask. ImGui doesn't say which
/// side, so it counts as both.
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
        int leftKey, rightKey;
        ImGuiKey left, right, either;
    };
    constexpr Modifier kModifiers[] = {
        {KMOD_LSHIFT, KMOD_RSHIFT, ImGuiKey_LeftShift, ImGuiKey_RightShift, ImGuiMod_Shift},
        {KMOD_LCTRL, KMOD_RCTRL, ImGuiKey_LeftCtrl, ImGuiKey_RightCtrl, ImGuiMod_Ctrl},
        {KMOD_LALT, KMOD_RALT, ImGuiKey_LeftAlt, ImGuiKey_RightAlt, ImGuiMod_Alt},
        {KMOD_LGUI, KMOD_RGUI, ImGuiKey_LeftSuper, ImGuiKey_RightSuper, ImGuiMod_Super},
    };

    ImGuiIO& io = ImGui::GetIO();
    for (const Modifier& modifier : kModifiers)
    {
        const bool leftStuck = (keys & modifier.leftKey) != 0;
        const bool rightStuck = (keys & modifier.rightKey) != 0;
        if (leftStuck)
            io.AddKeyEvent(modifier.left, false);
        if (rightStuck)
            io.AddKeyEvent(modifier.right, false);
        if (leftStuck && rightStuck)
            io.AddKeyEvent(modifier.either, false);
    }
}

} // namespace gv::app

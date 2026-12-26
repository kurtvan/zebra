// Stuck modifier keys (app/StuckKeys.hpp): what macOS's flags say is held, which keys are let go,
// and that SDL and ImGui both forget them.

#include "app/StuckKeys.hpp"

#include <SDL.h>
#include <catch2/catch_test_macros.hpp>

using namespace gv::app;

namespace {

// [NSEvent modifierFlags] bits: either side, then the left and right keys.
constexpr unsigned long kCommand = 0x100000;
constexpr unsigned long kLeftCommand = 0x08;
constexpr unsigned long kRightCommand = 0x10;
constexpr unsigned long kOption = 0x80000;

/// An ImGui that can run frames with no window, with SDL's modifiers cleared.
class KeyboardFixture
{
public:
    KeyboardFixture()
    {
        ImGui::CreateContext();
        ImGuiIO& io = ImGui::GetIO();
        io.IniFilename = nullptr;
        io.DisplaySize = ImVec2(100.f, 100.f);
        io.ConfigMacOSXBehaviors = true;
        io.BackendFlags |= ImGuiBackendFlags_RendererHasTextures;
        SDL_SetModState(KMOD_NONE);
    }

    ~KeyboardFixture()
    {
        SDL_SetModState(KMOD_NONE);
        ImGui::DestroyContext();
    }

    KeyboardFixture(const KeyboardFixture&) = delete;
    auto operator=(const KeyboardFixture&) -> KeyboardFixture& = delete;

    /// Presses a left modifier as SDL's events would.
    static void Press(int sdlKey, ImGuiKey key, ImGuiKey modifier)
    {
        SDL_SetModState(static_cast<SDL_Keymod>(SDL_GetModState() | sdlKey));
        ImGui::GetIO().AddKeyEvent(modifier, true);
        ImGui::GetIO().AddKeyEvent(key, true);
    }

    static void RunFrame()
    {
        ImGui::NewFrame();
        ImGui::EndFrame();
    }

    /// One app frame with macOS reporting `flags`.
    void CheckKeys(unsigned long flags)
    {
        LetGoOfKeys(m_watch.FindStuckKeys(ReadBelievedModifiers(), ReadHeldModifiers(flags)));
        RunFrame();
    }

private:
    StuckKeyWatch m_watch;
};

} // namespace

TEST_CASE("stuck keys: macOS's flags say which side is held")
{
    CHECK(ReadHeldModifiers(0) == 0);
    CHECK(ReadHeldModifiers(kCommand | kLeftCommand) == KMOD_LGUI);
    CHECK(ReadHeldModifiers(kCommand | kRightCommand) == KMOD_RGUI);
    CHECK(ReadHeldModifiers(kCommand) == KMOD_GUI);
    CHECK(ReadHeldModifiers(0x20000 | 0x40000 | kOption) == (KMOD_SHIFT | KMOD_CTRL | KMOD_ALT));
}

TEST_CASE("stuck keys: a key is stuck after two checks of being believed held and up")
{
    StuckKeyWatch watch;
    CHECK(watch.FindStuckKeys(KMOD_LGUI, 0) == 0);
    CHECK(watch.FindStuckKeys(KMOD_LGUI, 0) == KMOD_LGUI);

    // A release still on its way arrives before the next check.
    CHECK(watch.FindStuckKeys(KMOD_LALT, 0) == 0);
    CHECK(watch.FindStuckKeys(0, 0) == 0);

    // A press that has only just happened is left alone.
    CHECK(watch.FindStuckKeys(KMOD_LSHIFT, 0) == 0);
}

TEST_CASE_METHOD(KeyboardFixture, "stuck keys: a Cmd that macOS says is up is let go")
{
    Press(KMOD_LGUI, ImGuiKey_LeftSuper, ImGuiMod_Super);
    RunFrame();
    REQUIRE(ImGui::GetIO().KeyCtrl); // ImGui's name for Cmd on a Mac

    CheckKeys(0);
    CheckKeys(0);

    CHECK_FALSE(ImGui::GetIO().KeyCtrl);
    CHECK_FALSE(ImGui::IsKeyDown(ImGuiKey_LeftCtrl));
    CHECK((SDL_GetModState() & KMOD_GUI) == 0);
}

TEST_CASE_METHOD(KeyboardFixture, "stuck keys: only ImGui believing it is enough")
{
    ImGui::GetIO().AddKeyEvent(ImGuiMod_Alt, true);
    ImGui::GetIO().AddKeyEvent(ImGuiKey_LeftAlt, true);
    RunFrame();

    CheckKeys(0);
    CheckKeys(0);

    CHECK_FALSE(ImGui::GetIO().KeyAlt);
    CHECK_FALSE(ImGui::IsKeyDown(ImGuiKey_LeftAlt));
}

TEST_CASE_METHOD(KeyboardFixture, "stuck keys: a key really held stays, beside a stuck one")
{
    Press(KMOD_LGUI, ImGuiKey_LeftSuper, ImGuiMod_Super);
    Press(KMOD_LALT, ImGuiKey_LeftAlt, ImGuiMod_Alt);
    RunFrame();

    CheckKeys(kCommand | kLeftCommand);
    CheckKeys(kCommand | kLeftCommand);

    CHECK(ImGui::GetIO().KeyCtrl);
    CHECK_FALSE(ImGui::GetIO().KeyAlt);
    CHECK((SDL_GetModState() & (KMOD_GUI | KMOD_ALT)) == KMOD_LGUI);
}

TEST_CASE_METHOD(KeyboardFixture, "stuck keys: nothing changes when the app and macOS agree")
{
    CheckKeys(0);
    CheckKeys(kOption); // held, but the app hasn't been told: never pressed

    CHECK(SDL_GetModState() == KMOD_NONE);
    CHECK(ImGui::GetIO().KeyMods == 0);
}

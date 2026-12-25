#pragma once

// The window the audience sees: borderless, covering one display, with nothing in it but the
// picture. Its GL context shares textures with the editor's. OutputPresenter draws into it.

#include <cstdint>
#include <memory>

namespace gv::app {

class OutputWindow
{
public:
    /// Covers the display with this Core Graphics id, sharing textures with the GL context that
    /// is current. `hidden` (smoke runs) never puts it on screen. Null if the display is gone or
    /// there's no GL context for it. Main thread.
    static auto Open(std::uint32_t display, bool hidden) -> std::unique_ptr<OutputWindow>;

    /// Main thread, once no other thread uses its GL context.
    ~OutputWindow();
    OutputWindow(const OutputWindow&) = delete;
    auto operator=(const OutputWindow&) -> OutputWindow& = delete;

    /// Takes it off the screen at once; it may still be drawn into. Main thread.
    void Hide();

    /// True once its display was unplugged: the window left the screen, and stays off it even if
    /// the display comes back. Main thread.
    auto LostDisplay() const -> bool;

    auto WidthInPixels() const -> int;
    auto HeightInPixels() const -> int;

    /// Its GL context, for the one thread that draws.
    void MakeContextCurrent();
    void ReleaseContext();

    /// Shows what was drawn, without waiting for the display.
    void Swap();

private:
    struct Native;
    explicit OutputWindow(std::unique_ptr<Native> native);
    static void HideWhenUnplugged(Native& native, std::uint32_t display);

    std::unique_ptr<Native> m_native;
};

/// The Core Graphics id of the display with the menu bar.
auto MainDisplay() -> std::uint32_t;

} // namespace gv::app

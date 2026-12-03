#pragma once

// File > Render Video…'s dialog, drawn by the Shell. It asks for the video's Length, frame rate, codec, quality and
// range, then shows the render's progress with Cancel. It's modal, so editing is locked while a video renders.

#include "app/RenderChoices.hpp"

namespace gv::app {

class AppActions;
struct ShellState;

class RenderDialog
{
public:
    /// Opens when the app asks (ShellState::openRenderDialogSeconds) or a render is running; closes when it ends.
    void Draw(ShellState& state, AppActions& actions);

private:
    /// Length, frame rate, codec, quality, range, the tracks left out of the sound, and Render….
    void DrawChoices(const ShellState& state, AppActions& actions);
    /// Whole timeline or the loop region, and the Length.
    void DrawRange(const ShellState& state);
    /// The rendered frame, a progress bar, the time left and Cancel.
    static void DrawProgress(const ShellState& state, AppActions& actions);
    /// Which tracks the video's sound leaves out, and why (nothing if every track is in).
    static void DrawLeftOutTracks(const model::Timeline& timeline);

    RenderChoices m_choices;
    bool m_rendering{false}; //!< A render was running last frame.
};

} // namespace gv::app

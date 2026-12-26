#pragma once

// File > Render Video…'s dialog, drawn by the Shell. It offers presets, asks for the video's Length,
// frame rate, codec, quality and range (starting from the last render's), shows the render's
// progress with Cancel, then how it went with Reveal in Finder. It's modal, so editing is locked
// while a video renders.

#include "app/RenderChoices.hpp"

#include <string>

namespace gv::app {

class AppActions;
struct RenderPreset;
struct ShellState;

class RenderDialog
{
public:
    /// Opens when the app asks (ShellState::openRenderDialogSeconds) or a render is running; after
    /// a render, stays open to say how it went until closed.
    void Draw(ShellState& state, AppActions& actions);

private:
    /// Opens the popup when the app asks or a render starts without it (a smoke run).
    void OpenWhenAsked(const ShellState& state);
    /// The remembered frame rate, codec and quality, with the Length the app asked for.
    void StartFromLastRender(const ShellState& state);
    /// The progress, how the last render went, or the choices.
    void DrawPage(const ShellState& state, AppActions& actions);
    /// Presets, size, Length, frame rate, codec, quality, range, the tracks left out of the sound,
    /// and Render….
    void DrawChoices(const ShellState& state, AppActions& actions);
    /// One button per preset, and why the last one picked was refused.
    void DrawPresets(const ShellState& state, AppActions& actions);
    /// Sets the frame rate and the show's canvas size (one undoable edit), or says why it can't.
    void UsePreset(const RenderPreset& preset, const ShellState& state, AppActions& actions);
    /// The size the video will be, and where it comes from.
    static void DrawSize(const ShellState& state);
    /// Frame rate, codec and quality.
    void DrawFormat();
    /// "Saved the video" with Reveal in Finder, or why it wasn't saved; closes after a Cancel.
    void DrawOutcome(const ShellState& state);
    void CloseOutcome();
    /// Whole timeline or the loop region, and the Length.
    void DrawRange(const ShellState& state);
    void DrawRangeChoice(bool hasLoop);
    void DrawLength(double loopSeconds);
    static void DrawRenderedFrame(const ShellState& state);
    /// The rendered frame, a progress bar, the time left and Cancel.
    static void DrawProgress(const ShellState& state, AppActions& actions);
    /// Which tracks the video's sound leaves out, and why (nothing if every track is in).
    static void DrawLeftOutTracks(const model::Timeline& timeline);
    /// The files the video will do without, because they aren't there (nothing if all are).
    static void DrawMissingFiles(const ShellState& state);

    RenderChoices m_choices;
    bool m_rendering{false};      //!< A render was running last frame.
    bool m_showingOutcome{false}; //!< The last page: how the render went.
    std::string m_presetRefusal;  //!< Why the last preset picked can't be used; empty if it could.
};

} // namespace gv::app

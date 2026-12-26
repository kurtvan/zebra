// What the editor's panel files (Shell*.cpp) share: window names, the Scenes list's per-frame state and a few
// small widgets. Internal to the Shell: nothing outside src/app/Shell*.cpp includes it.

#pragma once

#include "app/Shell.hpp"

#include <imgui.h>

#include <functional>
#include <string>

namespace gv::app {

// Window names: ImGui saves the layout under these, so renaming one loses its place in saved layouts.
inline constexpr const char* kScenes = "Scenes";
inline constexpr const char* kProperties = "Scene";
inline constexpr const char* kSetup = "Setup";
inline constexpr const char* kNodeSettings = "Node settings";
inline constexpr const char* kLibrary = "Library";
inline constexpr const char* kOldPresets = "Presets"; //!< The panel the Library replaced (with the Videos panel).
inline constexpr const char* kOldPreview =
    "Preview"; //!< The live output's pane, now behind the Graph.
inline constexpr const char* kStatus = "Status";
inline constexpr const char* kMessages = "Messages";
inline constexpr const char* kNodes = "Nodes";
inline constexpr const char* kGraph = "Graph";

inline constexpr double kGpuBudgetMs = 1000.0 / 60.0; //!< Over this, the live scene can't keep up with 60 fps.

/// One frame of the Scenes list. Scene edits from the toolbar and the rows (drops, Duplicate, Delete) wait in
/// `pendingEdit` until after the table: an edit replaces the show at once, and the rest of the panel still walks
/// `count` scenes of the old one.
struct Shell::SceneListFrame
{
    SceneListFrame(const model::Performance& shown, int& selectedScene, int sceneCount)
        : performance(shown), selected(selectedScene), count(sceneCount)
    {
    }

    const model::Performance& performance;
    int& selected; //!< The app's selected scene.
    int count{0};
    int live{-1};
    int pending{-1};
    int hoveredScene{-1}; //!< The row under the pointer (or a drag).
    int moveFrom{-1};     //!< A row dropped on another, to move there.
    int moveTo{-1};
    std::function<void()> pendingEdit;
};

/// Queues `edited` as the frame's scene edit, labelled `label` for Undo.
void QueueSceneEdit(Shell::SceneListFrame& frame, AppActions& actions, model::Performance edited, std::string label);

/// Layouts saved before `window` existed don't place it: dock it with `neighbour` the first time.
void DockBesideOnFirstUse(const char* window, const char* neighbour);
/// The same, with the Library.
void DockWithLibraryOnFirstUse(const char* window);

/// A level meter, vertically centred on the current text line (a ProgressBar sits at the top of the line).
void LevelMeter(float level, float width, float height);

/// Setup's switch for the output window, the choice of its display, and how it's going.
void DrawOutputSetup(const ShellState& state, AppActions& actions);

/// The status bar's note that the output window is on, or what it waits for.
void DrawOutputReadout(const ShellState& state);

/// "128.0 BPM  bar 12 . 3", or why there's no clock.
auto ClockText(const io::ClockState& clock) -> std::string;

/// A small badge with an item's type ("Preset"), at `at`.
void TypeBadge(ImDrawList* draw, ImVec2 at, std::string name);

/// What a Library item does when dragged or double-clicked, for its tooltip.
auto ItemHint(const library::MediaItem& item) -> const char*;

/// Short notes about an item: missing, broken, heavy, missing textures. Empty if none. `details`, if given,
/// gets the longer explanation for a tooltip.
auto PresetNotes(const library::MediaItem& preset, const std::set<std::string>* availableTextures, std::string* details) -> std::string;

} // namespace gv::app

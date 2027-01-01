#pragma once

#include <filesystem>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

enum class MenuCommand
{
    New = 1,
    Open,
    Save,
    SaveAs,
    Reload,
    Undo,
    Redo,
    AddScene,
    DuplicateScene,
    DeleteScene,
    TriggerSelected,
    Fullscreen,
    OutputWindow, //!< Only the visuals, on the display chosen in Setup; again: off.
    ClearRecent,
    ToggleLeftPanes,   //!< Scenes.
    ToggleRightPanes,  //!< Scene, Setup.
    ToggleBottomPanes, //!< Library, Timeline, Nodes, Status, Messages.
    EditorView,        //!< The scene's picture in the graph's place, to drag on; again: the graph.
    Graph3D,           //!< The Graph panel shows the 3D graph; again: the 2D one.
    FocusMode,         //!< Hide all three; again: bring back what was open.
    RenderVideo,       //!< Render the show to an MP4 file.
    RecordTrace,       //!< Record a 10 s performance trace into the logs folder.
    OpenThemeFile,     //!< Open theme.json, the editor's colours, font and sizes.
    ResetTheme,        //!< Put the default theme back (keeping a copy of the old one).
    ExportSceneForWeb, //!< Write the selected scene and its media into a folder for the web player.
    LivePreview,       //!< Serve the scene being edited to a browser, live; again: stop.
    ExplainEverything, //!< Help on whatever is under the pointer, until chosen again (the ? key).
    LivePreviewOnNetwork, //!< Let other devices on the local network see it too, or not.
    OpenRecent = 1000,    //!< OpenRecent + n opens the n-th recent file.
};

/// Adds File, Edit, Scene, View, Performance and Help menus to the macOS menu bar (next to SDL's
/// application and Window menus).
/// Call once after SDL video is initialized.
void InstallMenus();

/// Menu commands chosen since the last call (menu clicks and key equivalents like Cmd+S).
auto TakeMenuCommands() -> std::vector<int>;

/// Enables or disables a command's menu item.
void SetMenuEnabled(MenuCommand command, bool enabled);

/// Shows a check mark next to a command's menu item.
void SetMenuChecked(MenuCommand command, bool checked);

/// Shows "Undo <label>" / "Redo <label>" (empty label: plain "Undo"/"Redo").
void SetUndoRedoLabels(const std::string& undo, const std::string& redo);

/// Rebuilds File > Open Recent.
void SetRecentFiles(const std::vector<std::filesystem::path>& files);

} // namespace gv::app

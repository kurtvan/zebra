// The editor window: AppActions (what the panels may ask the app to do), ShellState (what they read) and the
// Shell, which lays out the dock areas and draws every panel. Each panel lives in its own Shell*.cpp file
// (see docs/code-map.md); ShellPanels.hpp holds what they share.

#pragma once

#include "app/GraphEditor.hpp"
#include "app/MessageLog.hpp"
#include "app/RenderDialog.hpp"
#include "app/Settings.hpp"
#include "app/TimelinePane.hpp"
#include "app/VideoManager.hpp"
#include "engine/Engine.hpp"
#include "engine/TimelinePlayer.hpp"
#include "io/AudioClipCache.hpp"
#include "io/AudioInput.hpp"
#include "io/AudioOutput.hpp"
#include "io/MidiInput.hpp"
#include "library/Library.hpp"
#include "library/LibraryPane.hpp"
#include "model/Document.hpp"
#include "model/NodeList.hpp"
#include "model/PerformanceJson.hpp"
#include "thumbnails/PreviewRenderer.hpp"
#include "thumbnails/ThumbnailService.hpp"

#include <OpenGL/gl3.h>

#include <deque>
#include <filesystem>
#include <functional>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// What the editor UI can ask the app to do.
class AppActions
{
public:
    virtual ~AppActions() = default;

    // Document
    virtual void NewPerformance() = 0;
    virtual void OpenPerformance(const std::filesystem::path& file) = 0;
    virtual void SavePerformance() = 0;
    virtual void SavePerformanceAs() = 0;
    virtual void RevertPerformance() = 0;
    /// Replaces the performance with `edited` as one undoable step (see Document::Edit for `coalesceKey`).
    virtual void Edit(model::Performance edited, const std::string& label, const std::string& coalesceKey = {}) = 0;
    virtual void EndEdit() = 0; //!< Ends a coalesced edit (e.g. slider released).
    /// Edits scene `scene`'s graph through model::TryEditGraph: commits it as one undoable step if the graph
    /// stays valid, else changes nothing and returns every error.
    virtual auto EditGraph(int scene, const std::function<void(model::Graph&)>& edit, const std::string& label,
                           const std::string& coalesceKey = {}) -> std::vector<model::GraphError> = 0;
    virtual void Undo() = 0;
    virtual void Redo() = 0;

    // Playback and setup
    virtual void Trigger(int scene) = 0;
    virtual void TriggerItem(int scene, int item) = 0; //!< Go live on a preset entry (Scene::entries).
    /// Holds `input` of the live scene `scene`'s switcher, or resumes it (see NodeContext::ToggleSwitcherHold).
    virtual void ToggleSwitcherHold(int scene, const std::string& switcherId, int input) = 0;
    virtual void ResumeSwitcher(int scene, const std::string& switcherId) = 0;
    /// Takes `scene` live on `input` of its preset switcher (see NodeContext::GoLiveOnInput).
    virtual void GoLiveOnInput(int scene, const std::string& switcherId, int input) = 0;
    /// Clears ISF node `nodeId`'s buffers in scene `scene`'s loaded instances (see NodeContext::ResetShader).
    virtual void ResetShader(int scene, const std::string& nodeId) = 0;
    virtual void ToggleFullscreen() = 0;
    virtual void ToggleOutput() = 0; //!< Turns the output window on or off.
    virtual void ChooseOutputDisplay(const Display& display) = 0;   //!< Where it opens; remembered.
    virtual void SetAudioDevice(const std::string& deviceName) = 0; //!< Empty: system default.
    virtual void SetAudioOutput(const std::string& deviceName) = 0; //!< Where the timeline plays; empty: system default.
    virtual void PlayTimeline(bool play) = 0;                       //!< Plays or pauses the timeline.
    virtual void SetMidiChannel(int channel) = 0;
    virtual void AddLibraryFolder(const std::filesystem::path& folder) = 0;
    virtual void RemoveLibraryFolder(const std::filesystem::path& folder) = 0;
    virtual void SetTextureFolder(const std::filesystem::path& folder) = 0;
    virtual void ToggleFavourite(const std::string& id) = 0;
    virtual void RescanLibrary() = 0;
    virtual void SettingsChanged() = 0;

    // Video
    /// Asks where to save, then renders the show to an MP4 with `choices` (ShellState::render shows how far).
    virtual void RenderVideo(const RenderChoices& choices) = 0;
    virtual void CancelVideoRender() = 0; //!< Stops the render and deletes the unfinished file.
};

/// Everything the editor shows. Owned by the app; the shell only reads it, except `selectedScene`,
/// `droppedFiles` (consumed) and settings fields it edits.
struct ShellState
{
    const model::Document* document{nullptr};
    uint64_t showNumber{0}; //!< Goes up each time another show replaces the document.
    int* selectedScene{nullptr};
    bool* editorView{nullptr}; //!< The Graph panel shows the editor view (GraphEditorView.cpp).
    std::string nodeToSelect;  //!< --smoke-editor-view: the node to select, for one frame.
    std::vector<std::filesystem::path>* droppedFiles{nullptr};
    const std::vector<model::Issue>* issues{nullptr};
    /// What the live web preview leaves out of the scene, a sentence each; null while it's off.
    const std::vector<std::string>* webPreviewRefusals{nullptr};
    MessageLog* messages{nullptr};
    Settings* settings{nullptr};
    const engine::Engine* engine{nullptr};
    const OutputControl* output{nullptr};          //!< The output window.
    const std::vector<Display>* displays{nullptr}; //!< Plugged in now.
    std::uint32_t editorDisplay{0};                //!< The id of the one this window is on.
    const io::MidiInput* midi{nullptr};
    const io::AudioInput* audio{nullptr};
    engine::TimelinePlayer* timeline{nullptr}; //!< The timeline's transport (seek and loop; play through AppActions).
    const io::AudioClipCache* clips{nullptr};  //!< The timeline's decoded audio, for waveforms and clip lengths.
    const VideoManager* video{nullptr};
    const library::Library* library{nullptr};
    const library::Favourites* favourites{nullptr};
    const library::RecentlyUsed* recent{nullptr};
    const std::set<std::string>* availableTextures{nullptr};
    uint64_t libraryVersion{0}; //!< Changes whenever the library or favourites change.
    bool indexing{false};
    thumbnails::ThumbnailService* thumbnails{nullptr};
    thumbnails::PreviewRenderer* previews{nullptr}; //!< Draws the canvas's node previews.
    int indexProgress{0};
    GraphArtist* graphArtist{nullptr}; //!< Draws the 3D graph for the Graph pane.
    GLuint preview{0};
    float pinch{1.f}; //!< Trackpad pinch since the last frame, as a zoom factor (1: none).
    const std::deque<float>* frameIntervalsMs{nullptr};
    long long slowFrames{0};
    double liveGpuMs{-1.0}; //!< The live lane's GPU time over the last second; -1 if not known.
    const RenderProgress* render{nullptr}; //!< The video being rendered (editing is locked); null when none.
    double openRenderDialogSeconds{0.0};   //!< Above 0 for one frame: open the render dialog with this Length.
    const RenderOutcome* renderOutcome{nullptr}; //!< How the last render ended; null before one.
    bool hoverLibraryTiles{false}; //!< --smoke-library: the Library tiles take turns being hovered.
    int largestPicture{0}; //!< The widest or tallest picture the graphics can draw (0: not known).
};

/// The editor: preview, scene list, scene properties, the node canvas, setup, preset browser, status and messages.
class Shell
{
public:
    /// The current theme's font, sizes and colours (Theme.hpp) into ImGui's style. Call between
    /// frames: before the first one, and again whenever the theme changes.
    static void ApplyTheme();

    void Draw(ShellState& state, AppActions& actions);

    // Only the panel files use these; they're public so their file-local helpers can take them.
    struct SceneListFrame;  //!< One frame of the Scenes list (ShellPanels.hpp).
    struct LibraryTileSize; //!< The Library grid's tile measurements (ShellLibraryGrid.cpp).

private:

    // Shell.cpp: the dock areas and what goes in them.
    void LoadDeviceListsOnce();
    /// On the first frame: the default layout, or a saved one brought up to date.
    void BuildLayoutOnce(unsigned int dockspace);
    void BuildDefaultLayout(unsigned int dockspace);
    /// Every window in its default place.
    static void DockDefaultWindows(unsigned int dockspace);
    /// Each pane's window, but for the collapsed areas'.
    void DrawPanes(ShellState& state, AppActions& actions);
    /// Left/Right scene stepping and Space for the timeline, from anywhere, unless a render locks
    /// editing.
    void RunWindowKeys(ShellState& state, AppActions& actions);
    /// The Scenes list, or with its area collapsed, just the selection clamp and file drops it would do.
    void DrawLeftArea(ShellState& state, AppActions& actions);
    /// The Library, Timeline, Nodes, Status and Messages tabs.
    void DrawBottomArea(ShellState& state, AppActions& actions);
    /// Brings the Messages tab to the front, restoring the bottom area if it's hidden.
    void ShowMessagesTab(const ShellState& state, AppActions& actions);
    void DrawNewestMessage(const ShellState& state, AppActions& actions, float room);
    void DrawGraph(ShellState& state, AppActions& actions);
    /// The selected scene's graph over its picture, or a hint when no scene is selected.
    void DrawGraphOrHint(ShellState& state, AppActions& actions);
    /// The edge strips of collapsed areas, each with a button that brings its area back.
    void DrawCollapsedStrips(ShellState& state, AppActions& actions);
    /// A hide button in the tab bar of each open area.
    void DrawHideButtons(ShellState& state, AppActions& actions);
    /// Hands the thumbnail service what the canvas and the Library grid want this frame.
    void SendWantedThumbnails(const ShellState& state);

    // ShellScenes.cpp: the Scenes list's toolbar, keys and drops.
    void DrawScenes(ShellState& state, AppActions& actions);
    void DrawSceneToolbar(SceneListFrame& frame, AppActions& actions);
    void DrawAddSceneButton(SceneListFrame& frame, AppActions& actions);
    void DrawDuplicateSceneButton(SceneListFrame& frame, AppActions& actions);
    /// Presets dropped on the list but not on a row add a scene at the end.
    void AcceptPresetDropOnSceneList(ShellState& state, AppActions& actions, const SceneListFrame& frame);
    void MoveDraggedScene(AppActions& actions, SceneListFrame& frame);
    /// Up/Down, Enter, Delete and Cmd+D while the scene list has focus.
    void ApplySceneListKeys(AppActions& actions, SceneListFrame& frame);
    void DeleteSelectedScene(AppActions& actions, SceneListFrame& frame);
    void DuplicateSelectedScene(AppActions& actions, SceneListFrame& frame);
    /// Left/Right (and Page Up/Down) step through the scenes, whether or not the scene list is shown.
    void StepScenesWithKeys(const ShellState& state, AppActions& actions);

    // ShellSceneRows.cpp: the Scenes list's rows.
    void DrawSceneTable(ShellState& state, AppActions& actions, SceneListFrame& frame);
    void DrawSceneRow(ShellState& state, AppActions& actions, SceneListFrame& frame, int index);
    /// The scene's name: selects it, double-click goes live, and it's the row's drag source and drop target.
    void DrawSceneNameCell(AppActions& actions, SceneListFrame& frame, int index);
    /// Takes a scene (to move), a preset or a video dropped on row `index`.
    void AcceptDropOnSceneRow(ShellState& state, AppActions& actions, SceneListFrame& frame, int index);
    /// The right-click menu of row `index`: Go Live, Duplicate, Delete, Reveal.
    void DrawSceneRowMenu(AppActions& actions, SceneListFrame& frame, int index);
    void DrawDuplicateSceneItem(AppActions& actions, SceneListFrame& frame, int index);
    void DrawDeleteSceneItem(AppActions& actions, SceneListFrame& frame, int index);

    // ShellSceneDrops.cpp: presets and files put into scenes.
    /// Puts `preset` in scene `index` of `edited`: in the preset node selected on its canvas, else its first.
    void PutPreset(model::Performance& edited, int index, const std::filesystem::path& preset) const;
    void AssignPreset(ShellState& state, AppActions& actions, const std::filesystem::path& preset, int scene);
    /// Puts the preset in the live scene, in place of the preset entry on screen if it switches presets.
    /// Returns false when nothing is live.
    auto ReplaceLivePreset(const ShellState& state, AppActions& actions, const std::filesystem::path& preset) -> bool;
    void DoubleClickPreset(const ShellState& state, AppActions& actions, const std::filesystem::path& preset);
    /// In the canvas's clean view, a preset dropped anywhere on the picture goes into the live
    /// scene, whose picture it is (with the graph showing, the canvas takes the drop itself).
    void AcceptPresetDropOnPicture(const ShellState& state, AppActions& actions);
    /// Files dropped on the window: to the Graph if it's under the pointer, else into scene `hoveredScene`
    /// (or the selected or a new one); a show file opens.
    void AcceptDroppedFiles(ShellState& state, AppActions& actions, int hoveredScene);
    void PutDroppedFilesInScenes(ShellState& state, AppActions& actions, int hoveredScene);

    // ShellSceneProperties.cpp
    void DrawSceneProperties(ShellState& state, AppActions& actions);

    // ShellSetup.cpp
    void DrawSetup(ShellState& state, AppActions& actions);
    // ShellNodeSettings.cpp
    /// The selected node's settings, with room to read them.
    void DrawNodeSettings(ShellState& state, AppActions& actions);
    void DrawNodeSettingsOrHint(ShellState& state, AppActions& actions);
    void DrawCanvas(const ShellState& state, AppActions& actions);
    void DrawCanvasSizeFields(const ShellState& state, AppActions& actions);
    void DrawAudioInputSetup(ShellState& state, AppActions& actions);
    /// The Setup panel's Timeline section: where it plays (the transport is in the Timeline pane).
    void DrawTimelineOutput(ShellState& state, AppActions& actions);

    // ShellLibrary.cpp
    /// The Library pane: every media type in the library folders, to browse and drag onto the canvas.
    void DrawLibrary(ShellState& state, AppActions& actions);
    /// Search, type chips, filter, Hide broken and Grid.
    void DrawLibraryToolbar(ShellState& state, AppActions& actions);
    /// Searches again when the controls, the library or (for "In this show") the show changed.
    void RefreshLibraryResults(const ShellState& state);
    /// The result count, Rescan (or indexing progress) and the Folders popup.
    void DrawLibraryResultCount(const ShellState& state, AppActions& actions);
    /// The library folders and their categories, to narrow the results.
    void DrawLibraryCategories(const library::Library& library);
    void DrawLibraryResults(ShellState& state, AppActions& actions);
    void DrawLibraryList(ShellState& state, AppActions& actions);
    void DrawLibraryListRow(ShellState& state, AppActions& actions, const library::MediaItem& item);
    void ClickLibraryItem(ShellState& state, AppActions& actions, const library::MediaItem& item);
    /// The right-click menu of a Library item (call right after its item).
    void DrawLibraryItemMenu(ShellState& state, AppActions& actions, const library::MediaItem& item);
    void
    DrawSceneItemsForFile(ShellState& state, AppActions& actions, const library::MediaItem& item);
    /// The shaders shipped with the app, listed without a Remove button.
    static void DrawBuiltInShadersFolder();
    /// The library folders, each with a Remove button, and Add Folder (the Library pane and Setup).
    static void DrawLibraryFolders(const Settings& settings, AppActions& actions);

    // ShellLibraryGrid.cpp
    void DrawLibraryGrid(ShellState& state, AppActions& actions);
    void HoverNextTourTile(const LibraryTileSize& size, int columns); //!< --smoke-library
    void DrawLibraryTile(ShellState& state, AppActions& actions, const library::MediaItem& item, const LibraryTileSize& size);

    // ShellNodes.cpp
    /// The selected scene's nodes; clicking one selects it on the canvas and centres the view on it.
    void DrawNodes(ShellState& state, AppActions& actions);
    void DrawNodeTable(const std::vector<model::NodeRow>& rows, const model::Scene& scene);

    // ShellStatus.cpp
    void DrawStatus(const ShellState& state);
    void DrawMessages(const ShellState& state);
    void DrawStatusBar(ShellState& state, AppActions& actions);

    bool m_layoutBuilt{false};
    int m_showNodeSettingsTab{0}; //!< Frames until the Node settings tab is brought to the front.
    bool m_editorViewWasOpen{false};
    int m_showBrowserTab{0}; //!< Frames until the Library tab is brought to front.
    int m_showMessagesTab{0}; //!< Frames until the Messages tab is brought to the front.
    std::vector<std::string> m_audioDevices;
    std::vector<std::string> m_outputDevices;
    bool m_listsLoaded{false};
    int m_scrollToScene{-1};
    int m_canvasWidthField{-1};  //!< Canvas size being typed (-1: not editing).
    int m_canvasHeightField{-1};
    std::string m_nodeFilter;    //!< The Nodes pane's filter.
    GraphEditor m_graph;
    TimelinePane m_timeline;
    RenderDialog m_renderDialog;
    std::vector<thumbnails::Request> m_gridVisible; //!< The Library's thumbnails this frame.
    std::vector<thumbnails::Request> m_gridPrefetch;
    std::string m_tourTile;    //!< --smoke-library: the tile pretending to be hovered.
    std::string m_hoveredTile; //!< The Library tile under the pointer last frame (a video plays while hovered).

    // Library pane.
    library::PaneControls m_controls;
    library::Query m_lastQuery;
    uint64_t m_lastLibraryVersion{~0ull};
    uint64_t m_lastShowRevision{~0ull};
    std::vector<const library::MediaItem*> m_results; //!< Into the library's items or m_outside.
    std::vector<library::MediaItem> m_outside;        //!< "In this show": the show's files outside the library.
    std::set<std::string> m_inShow;                   //!< Ids of the show's files.
    std::string m_selectedItem;
};

} // namespace gv::app

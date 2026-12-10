// The App: the composition root. It creates the devices, caches, library and Engine, wires them
// together, and implements AppActions for the editor. Its functions live in App*.cpp, one file
// per job, as the sections below say.

#pragma once

#include "app/AppOptions.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/VideoManager.hpp"
#include "app/VideoRenderJob.hpp"
#include "common/SpscRingBuffer.hpp"
#include "engine/Engine.hpp"
#include "engine/TimelinePlayer.hpp"
#include "io/AudioClipCache.hpp"
#include "io/AudioInput.hpp"
#include "io/AudioOutput.hpp"
#include "io/MidiInput.hpp"
#include "library/Library.hpp"
#include "model/Document.hpp"
#include "thumbnails/ThumbnailService.hpp"

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <string>
#include <vector>

namespace gv::app {

class App final : public gv::app::AppActions
{
public:
    // App.cpp: startup, shutdown, settings and messages.
    App(SDL_Window* editorWindow, SDL_GLContext editorContext, AppOptions options);

    auto Initialize() -> bool;

    void Shutdown();

    void SettingsChanged() override;

    // AppDocument.cpp: the open show: new, open, save, edits, undo, recovery, recent files.
    void NewPerformance() override;

    void OpenPerformance(const std::filesystem::path& file) override;

    void SavePerformance() override;

    void SavePerformanceAs() override;

    void RevertPerformance() override;

    void Edit(gv::model::Performance edited, const std::string& label, const std::string& coalesceKey) override;

    void EndEdit() override;

    auto EditGraph(int scene, const std::function<void(gv::model::Graph&)>& edit, const std::string& label, const std::string& coalesceKey)
        -> std::vector<gv::model::GraphError> override;

    void Undo() override;

    void Redo() override;

    /// Replaces the open document and restarts playback with it.
    void LoadDocument(gv::model::Document document);

    void SaveTo(const std::filesystem::path& file);

    /// Asks to save unsaved changes. Returns false if the user cancelled.
    auto ConfirmDiscardChanges() -> bool;

    void AddRecent(std::filesystem::path file); // a copy: callers may pass a path from this very list

    auto RecoveryFile() const -> std::filesystem::path;

    /// Writes unsaved changes so a crash doesn't lose them.
    void WriteRecovery();

    void DeleteRecovery();

    /// After a crash: reopens the unsaved changes from the recovery copy.
    void RestoreRecovery();

    // AppEngine.cpp: the engine, audio devices, MIDI and the timeline.
    void SetAudioDevice(const std::string& deviceName) override;

    void SetAudioOutput(const std::string& deviceName) override;

    void PlayTimeline(bool play) override;

    void SetMidiChannel(int channel) override;

    void Trigger(int scene) override;

    void TriggerItem(int scene, int item) override;

    void JumpSwitcher(int scene, const std::string& switcherId, int input) override;

    void ResetShader(int scene, const std::string& nodeId) override;

    /// While the timeline plays, its scene cues cut to their scenes. Paused, they do nothing, so live
    /// performing is unaffected.
    void CutToCuedScene();

    /// Renders at the show's canvas size, or with Match screen at the native resolution of the screen the window
    /// is on, capped at kMaxRenderWidth wide. Cheap when nothing changed.
    void UpdateRenderSize();

    /// Hands the timeline to the player and starts decoding its clips.
    void SyncTimeline();

    /// Hands edits to the engine and video sources without stopping playback, and re-validates.
    void SyncEngine();

    // AppLibrary.cpp: the media library, favourites, recently used files and textures.
    void AddLibraryFolder(const std::filesystem::path& folder) override;

    void RemoveLibraryFolder(const std::filesystem::path& folder) override;

    void ToggleFavourite(const std::string& id) override;

    void SaveFavourites();

    /// Library files an edit added to the show count as recently used.
    void RecordAddedFiles(const std::vector<std::filesystem::path>& before);

    void RescanLibrary() override;

    void SetTextureFolder(const std::filesystem::path& folder) override;

    void InitializeLibrary();

    /// Takes a finished scan, and records what the engine learned about presets (heavy, broken).
    void UpdateLibrary(int frame);

    void SaveLibrary();

    // AppMenus.cpp: the menu bar's commands and states, and the window title.
    void HandleMenuCommands(bool& running);

    /// Menu item states and the window title, when they change.
    void UpdateChrome();

    // AppFrame.cpp: one frame: events, the engine's tick, drawing the editor or the visuals.
    void HandleEvent(const SDL_Event& event, bool& running);

    /// One output frame. Returns false when the smoke run is over.
    auto Frame(gv::app::Shell& shell, int frame) -> bool;

    /// Cmd+F, Esc and the Fullscreen button: only the visuals, on a full screen with no menu bar. macOS full
    /// screen (green button, Globe+F) is separate and keeps the editor; this enters it too if needed and
    /// leaves it again afterwards.
    void ToggleFullscreen() override;

    /// Hides the menu bar once macOS full screen has started, and leaves the visuals view if the window
    /// leaves macOS full screen some other way (Globe+F, the green button).
    void SyncFullscreen();

    // AppRender.cpp: File > Render Video….
    void RenderVideo(const gv::app::RenderChoices& choices) override;

    /// Keeps the render's choices and folder in settings.json (never the show), for the next one.
    void RememberRenderChoices(const gv::app::RenderChoices& choices,
                               const std::filesystem::path& folder);

    void CancelVideoRender() override;

    // AppSmoke.cpp: the --smoke test driver: cuts, reports, snapshots.
    auto SmokeSucceeded() const -> bool;

private:
    static constexpr const char* kLogCategory = "app";
    static constexpr int kLanes = 3;
    static constexpr int kPlaybackRate = 48000; //!< The timeline's decoded clips and its playback, whatever the devices run at.
    static constexpr size_t kFrameHistory = 240;
    static constexpr size_t kGpuWindowFrames = 60; //!< One second at 60 fps.
    static constexpr int kGpuSettleFrames = 30;
    static constexpr size_t kMaxMessages = 200;
    static constexpr double kRenderSliceMs = 30.0; //!< Of each editor frame spent rendering a video, so the window stays responsive.
    /// When the audio input doesn't answer in time (AudioInput::Open): it's taken if it answers later.
    static constexpr const char* kAudioSlowMessage =
        "The audio input isn't answering (another app may be holding it), so Zebra carries on without sound. It comes in if the input answers later.";
    static constexpr int kMaxRenderWidth = 1920; //!< Keeps Retina screens at a 1080p-class render (the M1 budgets).
    static constexpr size_t kMaxRecent = 10;
    static constexpr int kRecoveryIntervalFrames = 60 * 30; //!< Write a recovery copy of unsaved changes every ~30 s.

    using Clock = std::chrono::steady_clock;

    // App.cpp: startup, shutdown, settings and messages.
    void SaveSettings();

    void AddMessage(std::string message);

    // AppLibrary.cpp: the media library, favourites, recently used files and textures.
    void ApplyTexturePaths();

    // AppFrame.cpp: one frame: events, the engine's tick, drawing the editor or the visuals.
    void DrawEditor(gv::app::Shell& shell, GLuint presented);

    /// Everything the editor shows this frame, with `presented` as the Preview's picture.
    auto ShellStateForFrame(GLuint presented) -> gv::app::ShellState;

    /// The widest or tallest texture this Mac's graphics can draw into.
    static auto LargestPictureSize() -> int;

    /// Draws ImGui's frame into the editor window and shows it, once the engine's and the
    /// thumbnails' frames it draws are ready.
    void PresentEditorFrame();

    /// Makes the GPU wait for the engine's presented frame and the newest thumbnails.
    void WaitForFramesDrawnElsewhere();

    /// Fullscreen: only the visuals, letterboxed, no UI.
    void DrawFullscreen(GLuint presented);

    void RecordFrameInterval();

    /// Samples the live lane's GPU time: a one-second average for the editor, and per-scene averages for smoke runs.
    /// Skips the first half second after the live scene changes, while the new lane's timer average catches up.
    void RecordLiveGpu();

    /// The live lane's GPU ms over the last second, or -1 if not known.
    auto LiveGpuMs() const -> double;

    // AppRender.cpp: File > Render Video….
    /// Where the timeline's last clip ends, in seconds, once every clip is decoded (so a video has all its sound).
    auto DecodedTimelineSeconds() -> double;

    /// Starts rendering the show to `file` as `choices` say, at the canvas size, from the live scene (or the
    /// selected one), following the timeline's scene cues.
    void StartVideoRender(const std::filesystem::path& file, const gv::app::RenderChoices& choices);

    /// What the render draws: the canvas size, the chosen frame rate and stretch of the
    /// timeline, and the scene that's live (or selected) at the start.
    auto RenderSettingsFor(const gv::app::RenderChoices& choices) -> gv::engine::RenderSettings;

    /// Renders the next slice of the video. Returns the newest rendered frame, for the preview.
    auto ContinueVideoRender() -> GLuint;

    /// Tells the artist how the render went: in Messages, on the render dialog's last page, and with
    /// a chime and a Dock bounce when it's saved (a smoke run is told whether it passed instead).
    void ReportVideoRender(const std::string& error);

    // AppSmoke.cpp: the --smoke test driver: cuts, reports, snapshots.
    void PaceSmoke();

    void SmokeStep();

    /// --smoke-render: the dialog's defaults, with the smoke run's frame rate and length.
    void StartSmokeRender();

    /// --smoke-editor-snapshot: saves the editor window as a BMP once, after the asked-for time.
    void SnapshotEditorWhenDue(int width, int height);

    /// Writes the presented texture as a BMP.
    void SaveSnapshot(const std::filesystem::path& file);

    /// Writes bottom-up RGBA pixels (as GL reads them) as a 24-bit BMP.
    static void WriteBmp(const std::filesystem::path& file, const std::vector<unsigned char>& rgba, int width, int height);

    // AppSmokeEdits.cpp: the --smoke-edits and --smoke-layer scripted edits.
    /// --smoke-layer: rewires each scene's feedback video into the chosen preset input.
    void ApplySmokeLayer(gv::model::Performance& performance);

    /// --smoke-layer texture: a third of the way into each cut, the live scene's texture input is detached
    /// (its video goes back to feedback); two thirds in, it's attached again.
    void SmokeToggleTexture(double elapsed);

    /// The node canvas's edits on the live scene, through the same gate the canvas uses (EditGraph):
    /// 15 adds a Contrast node mid-chain, 16 moves a video wire from On top (or Feedback) to Before composite,
    /// 17 wires a chain into one of the preset's texture inputs, 18 deletes an effect node and bridges its wires.
    void SmokeCanvasEdit(int step, int live);

    /// Scripted edits while playing, one per second from 3 s, to exercise live updates of the engine.
    void SmokeEdits(double elapsed);


    SDL_Window* m_editorWindow;
    SDL_GLContext m_editorContext;
    AppOptions m_options;

    std::filesystem::path m_settingsFile;
    gv::app::Settings m_settings;
    bool m_settingsDirty{false};

    gv::app::VideoManager m_video; // declared before the engine: destroyed after it, so lanes never see freed textures
    gv::engine::Engine m_engine;
    gv::engine::EngineClock m_engineClock{gv::engine::EngineClock::Live()}; //!< What the engine's time follows: the wall clock.
    std::unique_ptr<gv::app::VideoRenderJob> m_renderJob; //!< A video being rendered (File > Render Video…).
    std::filesystem::path m_renderFile;                   //!< Where it goes.
    gv::app::RenderProgress m_renderProgress;             //!< How far it has got, for the render dialog.
    std::optional<gv::app::RenderOutcome> m_renderOutcome; //!< How the last render ended.
    double m_openRenderDialogSeconds{0.0};                //!< Set by File > Render Video…: open the dialog.
    bool m_fullscreen{false};          //!< Only the visuals (Cmd+F).
    bool m_nativeForFullscreen{false}; //!< The visuals view entered macOS full screen, so leaving it leaves that too.
    float m_pinch{1.f};                //!< Trackpad pinch collected for this frame (1: none).
    bool m_nativeSeen{false};          //!< The window has been in macOS full screen since the visuals view started.
    bool m_menuBarHidden{false};
    GLuint m_readFbo{0};
    gv::SpscRingBuffer<float> m_ring;
    std::vector<float> m_pcm = std::vector<float>(48000 * 2);
    gv::io::AudioInput m_audio;
    // In this order: the output plays the player, which reads the cache's clips.
    gv::io::AudioClipCache m_clips{kPlaybackRate};
    gv::engine::TimelinePlayer m_player{kPlaybackRate};
    gv::model::CueFollower m_cueFollower; //!< Where the playhead was last frame, for the scene cues.
    gv::io::AudioOutput m_output{[this](std::span<float> stereo) { m_player.Render(stereo); }};
    std::unique_ptr<gv::io::MidiInput> m_midi;

    gv::library::Library m_library;
    gv::library::Favourites m_favourites;
    gv::library::RecentlyUsed m_recent;
    gv::library::Indexer m_indexer;
    gv::thumbnails::ThumbnailService m_thumbnails;
    std::set<std::string> m_availableTextures;
    uint64_t m_libraryVersion{0};
    bool m_libraryDirty{false};

    gv::model::Document m_document;
    uint64_t m_syncedRevision{0};
    int m_selectedScene{-1};
    std::vector<std::filesystem::path> m_droppedFiles;
    std::string m_windowTitle;
    std::vector<gv::model::Issue> m_issues;
    std::deque<std::string> m_messages;

    std::deque<float> m_frameIntervals;
    std::deque<double> m_gpuWindow;                       //!< The live lane's GPU ms, last second.
    std::map<int, std::pair<double, long long>> m_gpuByScene; //!< Live GPU ms sum and samples per scene (smoke summary).
    int m_gpuScene{-1};
    int m_gpuSettle{0};
    long long m_slowFrames{0};
    Clock::time_point m_lastFrame{};

    Clock::time_point m_smokeStart{};
    Clock::time_point m_smokeDeadline{};
    int m_smokeLastCut{-1};
    int m_smokeToggleStep{-1};
    std::map<std::string, std::string> m_smokeDetached; //!< Scene id -> the texture its video was detached from.
    int m_smokeCuts{0};
    bool m_smokeDone{false};
    bool m_editorSnapshotTaken{false};
    int m_smokeEditStep{-1};
    int m_smokeCanvasRefusals{0};
    double m_smokeCanvasEditAt{-1.0}; //!< When the last canvas edit ran (smoke seconds), until its held ticks are counted.
    long long m_smokeCanvasHeldBefore{0};
    long long m_smokeCanvasHeld{0};
    double m_smokeNextReport{0.0};
    std::mt19937 m_smokeRandom{12345};
    bool m_smokeOk{false};
    bool m_smokeRenderStarted{false};
};

} // namespace gv::app

// The App: the composition root. It creates the devices, caches, library and Engine, wires them
// together, and implements AppActions for the editor. Its functions live in App*.cpp, one file
// per job, as the sections below say. Only main.cpp and those files include it.

#pragma once

#include "app/AppGraphArtist.hpp"
#include "app/AppOptions.hpp"
#include "app/LiveOutput.hpp"
#include "app/LivePreviewSession.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/StuckKeys.hpp"
#include "app/VideoManager.hpp"
#include "app/VideoRenderJob.hpp"
#include "app/WebFallbackRender.hpp"
#include "app/WindowSwap.hpp"
#include "common/FileStatus.hpp"
#include "common/GpuTimer.hpp"
#include "common/SpscRingBuffer.hpp"
#include "common/metrics/FrameClock.hpp"
#include "common/metrics/LatencyLedger.hpp"
#include "common/metrics/MetricsSampler.hpp"
#include "engine/Engine.hpp"
#include "engine/FileWatcher.hpp"
#include "engine/ProjectmGlGauges.hpp"
#include "engine/TimelinePlayer.hpp"
#include "io/AudioClipCache.hpp"
#include "io/AudioInput.hpp"
#include "io/AudioOutput.hpp"
#include "io/MidiInput.hpp"
#include "library/Library.hpp"
#include "model/Document.hpp"
#include "model/WebExport.hpp"
#include "thumbnails/PreviewRenderer.hpp"
#include "thumbnails/ThumbnailService.hpp"

#include <SDL.h>

#include <OpenGL/gl3.h>

#include <chrono>
#include <deque>
#include <filesystem>
#include <future>
#include <map>
#include <memory>
#include <optional>
#include <random>
#include <set>
#include <span>
#include <string>
#include <utility>
#include <vector>

namespace gv::app {

enum class MenuCommand; // macos/Menu.hpp

/// An export folder for the web, written: whether the scene was exported, and how it went.
struct WrittenWebFolder {
    bool exported{false};
    std::string message;
};

inline constexpr const char* kLogCategory = "app";

class App final : public AppActions
{
public:
    using Clock = std::chrono::steady_clock;

    App(SDL_Window* editorWindow, SDL_GLContext editorContext, AppOptions options);

    /// Starts the engine, devices and library and opens the first show. False if the engine
    /// couldn't start.
    auto Initialize() -> bool;

    /// Saves what needs saving and stops the threads and devices.
    void Shutdown();

    /// One window event: quitting (after asking about unsaved changes), Finder drops, moving to
    /// another screen, a removed audio input, Esc in fullscreen.
    void ReactToEvent(const SDL_Event& event, bool& running);

    /// One output frame. Returns false when the smoke run is over.
    auto Frame(Shell& shell, int frame) -> bool;

    /// Whether the smoke run passed (its process's exit status).
    auto SmokeSucceeded() const -> bool;

    // AppActions, in the files below.
    void NewPerformance() override;
    void OpenPerformance(const std::filesystem::path& file) override;
    void SavePerformance() override;
    void SavePerformanceAs() override;
    void RevertPerformance() override;
    void Edit(model::Performance edited,
              const std::string& label,
              const std::string& coalesceKey) override;
    void EndEdit() override;
    auto EditGraph(int scene,
                   const std::function<void(model::Graph&)>& edit,
                   const std::string& label,
                   const std::string& coalesceKey) -> std::vector<model::GraphError> override;
    void Undo() override;
    void Redo() override;
    void SetAudioDevice(const std::string& deviceName) override;
    void SetAudioOutput(const std::string& deviceName) override;
    void PlayTimeline(bool play) override;
    void SetMidiChannel(int channel) override;
    void Trigger(int scene) override;
    void TriggerItem(int scene, int item) override;
    void ToggleSwitcherHold(int scene, const std::string& switcherId, int input) override;
    void ResumeSwitcher(int scene, const std::string& switcherId) override;
    void GoLiveOnInput(int scene, const std::string& switcherId, int input) override;
    void ResetShader(int scene, const std::string& nodeId) override;
    void AddLibraryFolder(const std::filesystem::path& folder) override;
    void RemoveLibraryFolder(const std::filesystem::path& folder) override;
    void ToggleFavourite(const std::string& id) override;
    void RescanLibrary() override;
    void SetTextureFolder(const std::filesystem::path& folder) override;
    void SettingsChanged() override;
    void RenderVideo(const RenderChoices& choices) override;
    void CancelVideoRender() override;

    /// Cmd+F, Esc and the Fullscreen button: only the visuals, on a full screen with no menu
    /// bar. macOS full screen (green button, Globe+F) is separate and keeps the editor; this
    /// enters it too if needed and leaves it again afterwards.
    void ToggleFullscreen() override;
    void ToggleOutput() override;
    void ChooseOutputDisplay(const Display& display) override;

private:
    static constexpr int kLanes = 3;
    /// The timeline's decoded clips and its playback, whatever the devices run at.
    static constexpr int kPlaybackRate = 48000;
    static constexpr size_t kFrameHistory = 240;
    static constexpr size_t kGpuWindowFrames = 60; //!< One second at 60 fps.
    static constexpr int kGpuSettleFrames = 30;
    /// Of each editor frame spent rendering a video, so the window stays responsive.
    static constexpr double kRenderSliceMs = 30.0;
    /// When the audio input doesn't answer in time (AudioInput::Open): it's taken if it answers
    /// later.
    static constexpr const char* kAudioSlowMessage =
        "The audio input isn't answering (another app may be holding it), so Zebra carries on "
        "without sound. It comes in if the input answers later.";
    /// Keeps Retina screens at a 1080p-class render (the M1 budgets).
    static constexpr int kMaxRenderWidth = 1920;
    static constexpr size_t kMaxRecent = 10;
    /// Write a recovery copy of unsaved changes every ~30 s.
    static constexpr int kRecoveryIntervalFrames = 60 * 30;

    /// What one of the smoke run's canvas edits did, and why it was refused if it was.
    struct CanvasEdit {
        std::string what{"nothing to do"};
        std::vector<model::GraphError> errors;
    };

    // App.cpp: startup, shutdown, settings and messages.
    void LoadSettings();
    void StartMetrics();
    void StartThumbnails();
    void OpenAudioInput();
    void OpenFirstShow();
    void SaveSettings();
    void AddMessage(std::string message);

    // AppDocument.cpp: the open show: loading, saving, recovery and recent files.
    /// Replaces the open document and restarts playback with it.
    void LoadDocument(model::Document document);
    /// Saves to `file` unless the show has errors.
    void SaveTo(const std::filesystem::path& file);
    /// Asks to save unsaved changes. Returns false if the user cancelled.
    auto ConfirmDiscardChanges() -> bool;
    /// Puts `file` at the top of File > Open Recent. A copy: callers may pass a path from that
    /// very list.
    void AddRecent(std::filesystem::path file);
    auto RecoveryFile() const -> std::filesystem::path;
    /// Writes unsaved changes so a crash doesn't lose them.
    void WriteRecovery();
    void DeleteRecovery();
    /// After a crash: reopens the unsaved changes from the recovery copy.
    void RestoreRecovery();

    // AppEngine.cpp: the engine, audio devices, MIDI and the timeline.
    /// Audio captured since the last frame, the MIDI clock and the timeline into the engine's
    /// tick (or the next slice of a video render). Returns the texture to show.
    auto TickEngine() -> GLuint;
    void TellAudioInputNews();
    void TellAudioInputNotOpen(const std::string& deviceName);
    void TriggerSceneFromMidi();
    /// While the timeline plays, its scene cues cut to their scenes. Paused, they do nothing, so
    /// live performing is unaffected.
    void CutToCuedScene();
    /// Renders at the show's canvas size, or with Match screen at SizeToMatch, capped at
    /// kMaxRenderWidth wide. Cheap when nothing changed.
    void UpdateRenderSize();
    /// The size "Match screen" renders at before the cap: the output's display while it's on
    /// (also while that is unplugged for a moment), else the editor's.
    auto SizeToMatch() const -> std::optional<std::pair<int, int>>;
    /// The window's screen in pixels, or nothing if SDL doesn't know it.
    auto ScreenPixelSize() const -> std::optional<std::pair<int, int>>;
    /// Hands the timeline to the player and starts decoding its clips.
    void SyncTimeline();
    /// Hands edits to the engine and video sources without stopping playback, and re-validates.
    /// During a slider drag whose edit only moves setting values, the engine gets just those
    /// (SyncEngineValues); the full sync follows when the drag ends (EndEdit).
    void SyncEngine(bool duringDrag = false);
    void SyncEngineValues();
    void SyncEngineFully();

    /// Checks the show's files again when one turned up or went away.
    void FollowFiles();

    // AppLibrary.cpp: the media library, favourites, recently used files and textures.
    void SaveFavourites();
    /// Library files an edit added to the show count as recently used.
    void RecordAddedFiles(const std::vector<std::filesystem::path>& before);
    void InitializeLibrary();
    /// The user's library folders, then the shaders shipped with the app.
    auto LibraryFoldersToScan() const -> std::vector<std::filesystem::path>;
    /// Takes a finished scan, and records what the engine and thumbnails learned about presets
    /// (heavy, broken).
    void UpdateLibrary(int frame);
    void TakeFinishedScan();
    void RecordPresetMeasurements();
    void RecordThumbnailFindings();
    void SaveLibrary();
    void ApplyTexturePaths();

    // AppMenus.cpp: the menu bar's commands and states, and the window title.
    void RunMenuCommands();
    void RunMenuCommand(int command);
    auto RunFileCommand(MenuCommand command) -> bool;
    auto RunSceneCommand(MenuCommand command) -> bool;
    auto RunViewCommand(MenuCommand command) -> bool;
    auto RunToolCommand(MenuCommand command) -> bool;
    void OpenRecentFile(size_t index);
    void OpenChosenPerformance();
    void AddSceneAfterSelected();
    void DuplicateSelectedScene();
    void DeleteSelectedScene();
    void TogglePaneArea(PaneArea area);
    void ClearRecentFiles();
    /// Menu item states and the window title, when they change.
    void UpdateMenusAndTitle();
    void UpdateMenuStates();
    void UpdateWindowTitle();

    // AppLatency.cpp: how long inputs, MIDI cuts, modulation and audio take to reach the screen.
    /// Remembers when an input event (mouse, keys) happened, until a frame shows it.
    void NoteInputEvent(const SDL_Event& event);
    /// After a swap: measures what the frame just shown brought to the screen.
    void MeasureShownFrameLatency();
    void ReportShownLatencies(const metrics::ShownLatencies& shown);
    void ReportAudioStages(const metrics::AudioStages& stages);
    void TraceInputArrow(std::uint64_t inputNs, std::uint64_t flow);

    // AppFrame.cpp: one frame: events, drawing the editor or the visuals, frame times.
    void TakeDroppedFile(char* file);
    /// What the window shows this frame.
    enum class WindowFrame
    {
        None,       //!< Nothing (--smoke-no-editor).
        Editor,     //!< The editor's UI.
        Fullscreen, //!< Only the visuals.
    };
    void LetGoOfStuckKeys();
    void TickEngineAndDrawWindow(Shell& shell);
    auto BuildWindowFrame(Shell& shell, GLuint picture) -> WindowFrame;
    void ShowWindowFrame(WindowFrame frame, GLuint presented);
    void WaitToTickJustInTime();
    /// Hands the engine's newest frame to the output window, if it's open.
    void ShowOnOutput(GLuint presented);
    void NoteTickReady();
    void SaveWhenDue(int frame);
    void BuildEditorFrame(Shell& shell, GLuint picture);
    void RememberHelpWasOpened();
    /// Everything the editor shows this frame, with `presented` as the picture behind the Graph.
    auto ShellStateForFrame(GLuint presented) -> ShellState;
    void AddLibrary(ShellState& state);
    void AddRenderProgress(ShellState& state);
    /// The widest or tallest texture this Mac's graphics can draw into.
    static auto LargestPictureSize() -> int;
    /// Draws ImGui's frame into the editor window and shows it, once the engine's and the
    /// thumbnails' frames it draws are ready.
    void PresentEditorFrame();
    void DrawImGuiIntoWindow(int width, int height);
    /// Shows the window's frame, and tells the metrics how long the frame took (to when it
    /// reaches the screen), how much of it was spent working, and what it brought to the screen.
    void SwapAndCountFrame(metrics::FrameClock& frames);
    /// Sends the editor window's GPU zone times to the metrics as they arrive.
    void ReportEditorGpuToMetrics();
    /// Makes the GPU wait for the engine's presented frame and the newest thumbnails.
    void WaitForFramesDrawnElsewhere();
    /// Fullscreen: only the visuals, letterboxed, no UI.
    void DrawFullscreen(GLuint presented);
    void DrawLetterboxed(GLuint presented, int windowWidth, int windowHeight);
    void EnterFullscreenVisuals(bool native);
    void LeaveFullscreenVisuals(bool native);
    void ForgetKeysPressedOverVisuals() const;
    /// Hides the menu bar once macOS full screen has started, and leaves the visuals view if
    /// the window leaves macOS full screen some other way (Globe+F, the green button).
    void SyncFullscreen();
    void RecordFrameInterval();
    /// Samples the live lane's GPU time: a one-second average for the editor, and per-scene
    /// averages for smoke runs. Skips the first half second after the live scene changes,
    /// while the new lane's timer average catches up.
    void RecordLiveGpu();
    /// The live lane's GPU ms over the last second, or -1 if not known.
    auto LiveGpuMs() const -> double;

    // AppOutput.cpp: the output window and the displays it can go on.
    void FollowDisplays();
    /// While a menu or a dialog holds up the editor's frames: ticks the engine and shows its
    /// frames in the output window, if that's open, so the audience never sees the show stop.
    void KeepOutputMoving();
    /// What's plugged in now, and which display the editor is on.
    void UpdateDisplays();
    void TellOutputState();

    // AppTheme.cpp: theme.json, the editor's colours, font and sizes, kept live.
    /// Reads theme.json (writing the default theme there first if it's missing) and applies it.
    void LoadTheme();
    /// About four times a second: reloads and applies theme.json if it was saved since.
    void ReloadThemeWhenChanged(int frame);
    /// Reads theme.json and draws with it; each bad key keeps its default and is logged.
    void UseThemeFile();
    /// View > Open Theme File: opens theme.json in the app the Mac opens JSON with.
    void OpenThemeFile();
    /// View > Reset Theme: keeps a copy of theme.json, then puts the default theme back.
    void ResetTheme();

    // AppTrace.cpp: Performance > Record Trace and --perf-trace: a Perfetto trace of the stages.
    /// Starts the trace --perf-trace asks for, if any.
    void StartTraceFromOptions();
    /// Records a trace into `file` for `seconds` (0: until the app quits).
    void StartTrace(const std::filesystem::path& file, double seconds);
    /// Records a 10 s trace into the logs folder (Performance > Record 10 s Trace).
    void RecordTraceForTenSeconds();
    /// Once a frame: reads finished GPU zones and saves the trace when its time is up.
    void FollowTrace();
    /// Stops the trace and saves it, telling the artist where.
    void FinishTrace();

    // AppWebExport.cpp: File > Export Scene for Web….
    /// Asks for a folder and writes the selected scene and its media into it for the web player.
    /// Refused while an earlier export is still being written.
    void ExportSelectedSceneForWeb();
    /// Writes `plan` into `folder` on a background thread, and renders scene `sceneId`'s fallback
    /// clip into it on another.
    void StartWebExport(const model::WebExportPlan& plan,
                        const std::string& sceneId,
                        const std::filesystem::path& folder);
    /// A message about each file the scene misses.
    void SayWhatExportMisses(const std::string& sceneId);
    /// Starts the fallback clip's render. Says why it couldn't start in m_webFallbackError.
    void StartWebFallback(const std::string& sceneId, const std::filesystem::path& folder);
    /// Once a frame: tells the artist how the export went, once the folder and the clip are
    /// written.
    void ReportFinishedWebExport();
    /// Why the fallback clip wasn't made, or empty if it was. Ends its render.
    auto FinishWebFallback() -> std::string;
    /// --smoke-export-web: starts exporting the show's first scene into the smoke run's folder.
    void StartSmokeWebExport();

    // AppLivePreview.cpp: View > Live Web Preview.
    /// Starts it and opens its page in the browser, or stops it.
    void ToggleLivePreview();
    /// Changes who may see it, starting it again if it's on.
    void ToggleLivePreviewNetwork();
    /// False if it couldn't start (the artist is told why).
    auto StartLivePreview() -> bool;
    void StopLivePreview();
    /// Its addresses, for Messages.
    auto DescribeLivePreview() const -> std::string;
    /// Once a frame: sends the selected scene to the open pages if it changed.
    void PublishLivePreview();
    /// --smoke-live-preview: true if it serves the scene, or the run didn't ask.
    auto SmokeLivePreviewPassed() const -> bool;

    // AppRender.cpp: File > Render Video….
    /// Keeps the render's choices and folder in settings.json (never the show), for the next one.
    void RememberRenderChoices(const RenderChoices& choices, const std::filesystem::path& folder);
    /// Where the timeline's last clip ends, in seconds, once every clip is decoded (so a video
    /// has all its sound).
    auto DecodedTimelineSeconds() -> double;
    /// Starts rendering the show to `file` as `choices` say, at the canvas size, from the live
    /// scene (or the selected one), following the timeline's scene cues.
    void StartVideoRender(const std::filesystem::path& file, const RenderChoices& choices);
    /// What the render draws: the canvas size, the chosen frame rate and stretch of the
    /// timeline, and the scene that's live (or selected) at the start.
    auto RenderSettingsFor(const RenderChoices& choices) -> engine::RenderSettings;
    /// Renders the next slice of the video. Returns the newest rendered frame, for the preview.
    auto ContinueVideoRender() -> GLuint;
    /// Tells the artist how the render went: in Messages, on the render dialog's last page, and
    /// with a chime and a Dock bounce when it's saved (a smoke run is told whether it passed
    /// instead).
    void ReportVideoRender(const std::string& error);

    // AppSmoke.cpp: the --smoke test driver: cuts, reports, snapshots.
    /// Holds hidden windows (which don't wait for vsync) to about 60 frames a second.
    void PaceSmoke();
    /// --smoke-output: a pretend display for the output window, unplugged for the middle third of
    /// the run with --smoke-output-unplug. It's hidden, and as big as the main display.
    auto SmokeDisplays() const -> std::vector<Display>;
    /// --smoke-menu-open: 2 s in, holds up the editor's frames once, as an open menu does.
    void HoldAsAMenuWhenDue(double elapsed);
    /// True if the output window is open, or the run didn't ask for it.
    auto SmokeOutputPassed() const -> bool;
    /// --smoke-editor-busy: works for that long.
    void KeepEditorBusyWhenAsked() const;
    /// One frame of the smoke run: its edits, cuts and reports, and its end.
    void SmokeStep();
    void StartSmokeClockOnce();
    void PushInputWhenDue(double elapsed);
    void RunSmokeRender();
    void RunSmokeWebExport();
    /// --smoke-render: the dialog's defaults, with the smoke run's frame rate and length.
    void StartSmokeRender();
    void RunSmokeEditsWhenAsked(double elapsed);
    void CountHeldTicksAfterCanvasEdit(double elapsed);
    [[noreturn]] void SimulateCrash();
    void CutWhenDue(double elapsed, const model::Performance& performance);
    auto SnapshotFileBeforeCut() const -> std::filesystem::path;
    auto SmokeSceneForCut(int cut, const model::Performance& performance) -> int;
    void ReportSoakWhenDue(double elapsed);
    void FinishSmokeRun(double elapsed, const model::Performance& performance);
    void LogSmokeTotals(double elapsed,
                        const engine::Engine::Stats& stats,
                        const model::Performance& performance);
    void LogSmokeScene(int scene,
                       const engine::Engine::Stats& stats,
                       const model::Performance& performance);
    auto SmokeSceneGpuText(int scene) const -> std::string;
    auto SmokeSceneVideosText(int scene) const -> std::string;
    void LogMidiClock();
    /// --smoke-editor-snapshot: saves the editor window as a BMP once, after the asked-for time.
    void SnapshotEditorWhenDue(int width, int height);
    void PointAtSmokeHelp(); //!< --smoke-help
    void ClickSmokePlaces(); //!< --smoke-clicks
    void LogSmokeHelp();
    /// Writes the presented texture as a BMP.
    void SaveSnapshot(const std::filesystem::path& file);
    /// Writes bottom-up RGBA pixels (as GL reads them) as a 24-bit BMP.
    static void WriteBmp(const std::filesystem::path& file,
                         const std::vector<unsigned char>& rgba,
                         int width,
                         int height);

    // AppSmokeEdits.cpp: the --smoke-edits and --smoke-layer scripted edits.
    /// --smoke-layer: rewires each scene's feedback video into the chosen preset input.
    void ApplySmokeLayer(model::Performance& performance);
    /// --smoke-layer texture: a third of the way into each cut, the live scene's texture input
    /// is detached (its video goes back to feedback); two thirds in, it's attached again.
    void SmokeToggleTexture(double elapsed);
    void DetachLiveTexture(int live);
    void AttachLiveTextureAgain(int live);
    /// Scripted edits while playing, one per second from 3 s, to exercise live updates of the
    /// engine.
    void SmokeEdits(double elapsed);
    void SmokeMoveLastSceneToTop();
    void SmokeChangeLivePreset(int live);
    void SmokeChangeLiveOpacity(int live);
    void SmokeDeleteLiveScene(int live);
    void SmokeUndoEverything(const char* what);
    /// From 26 s to 29 s, a slider on the live scene moves every frame, as a hand dragging it
    /// would; the syncs/s metric shows what each frame costs.
    void SmokeDragSliderWhenDue(double elapsed);
    void SmokeDragSliderFrame(int live, double elapsed);
    /// Preset switcher jumps: into a scene switching presets at its third entry (step 5), then
    /// within it to the second, with that entry's look changed while live (step 7).
    void SmokeJumpIntoSwitcher(int step);
    /// Dropping a preset on the live picture: replaces the preset entry on screen in the live
    /// scene.
    void SmokeReplaceLiveSwitcherPreset(int live);
    void LogSwitcherPositions();
    /// --smoke-hold-input: clicks that input of the live scene's first switcher, once.
    void SmokeHoldInputWhenDue(double elapsed);

    // AppSmokeCanvas.cpp: the canvas's edits during --smoke-edits.
    /// The node canvas's edits on the live scene, through the same gate the canvas uses
    /// (EditGraph): 15 adds a Contrast node mid-chain, 16 moves a video wire from On top (or
    /// Feedback) to Before composite, 17 wires a chain into one of the preset's texture inputs,
    /// 18 deletes an effect node and bridges its wires.
    void SmokeCanvasEdit(int step, int live);
    void GiveSceneAVideo(int scene);
    auto AddContrastMidChain(int live) -> CanvasEdit;
    auto RewireVideoBeforeComposite(int live) -> CanvasEdit;
    auto WireChainIntoTexture(int live) -> CanvasEdit;
    auto DeleteEffectAndBridge(int live) -> CanvasEdit;
    void LogCanvasEdit(int live, const CanvasEdit& edit, double mainThreadMs);

    /// Smoke runs never wait on a display, which may be asleep, unless they're told to.
    static auto PaceOf(const AppOptions& options) -> OutputPace
    {
        const bool onTimer = options.smoke && !options.smokeVsync;
        return onTimer ? OutputPace::Timer : OutputPace::Display;
    }

    SDL_Window* m_editorWindow;
    SDL_GLContext m_editorContext;
    AppOptions m_options;
    WindowSwap m_windowSwap{m_editorWindow, PaceOf(m_options) == OutputPace::Display};

    metrics::MetricsSampler m_metrics;
    metrics::FrameClock m_editorFrames{"editor"};
    /// This window showing only the visuals. The output window counts its own.
    metrics::FrameClock m_outputFrames{"output"};
    metrics::Gauge m_editorGpuGauge{"editor", metrics::GaugeKind::GpuMs};
    engine::ProjectmGlGauges m_projectmGlObjects;
    Clock::time_point m_lastSwap{}; //!< When the window last showed a frame.
    TickScheduler m_tickScheduler;  //!< When each frame's engine tick starts.
    std::uint64_t m_tickStartedNs{0}; //!< This frame's tick, until its frame is ready; 0: none.
    metrics::LatencyLedger m_latency;
    metrics::Latency m_inputLatency{"input"};
    metrics::Latency m_midiCutLatency{"midi cut"};
    metrics::Latency m_modulationLatency{"modulation"};
    metrics::Latency m_audioLatency{"audio"};
    metrics::Latency m_laneFrameAge{"lane frame age"};
    /// The audio latency's stages, in order (metrics::AudioStages).
    metrics::Latency m_audioToTick{"audio stage 1: to the tick"};
    metrics::Latency m_tickToLane{"audio stage 2: to the lane"};
    metrics::Latency m_laneDraw{"audio stage 3: lane draw"};
    metrics::Latency m_laneToOutput{"audio stage 4: to the output"};
    metrics::Latency m_outputToSwap{"audio stage 5: to the swap"};
    metrics::Latency m_swapToScreen{"audio stage 6: to the screen"};
    profiler::Track* m_inputTrack{nullptr}; //!< Inputs in a trace, the start of their arrows.

    std::filesystem::path m_settingsFile;
    std::filesystem::path m_themeFile;
    engine::FileWatcher m_themeWatcher;
    Settings m_settings;
    bool m_settingsDirty{false};

    /// The output window, on the audience's display.
    LiveOutput m_liveOutput{PaceOf(m_options), m_options.smoke};
    OutputControl m_outputControl{m_liveOutput}; //!< Opens and closes it.
    std::vector<Display> m_displays;             //!< Plugged in now.
    std::uint32_t m_editorDisplay{0};            //!< The id of the one the editor is on.

    // Declared before the engine: destroyed after it, so lanes never see freed textures.
    VideoManager m_video;
    engine::Engine m_engine;
    /// What the engine's time follows: the wall clock.
    engine::EngineClock m_engineClock{engine::EngineClock::Live()};
    std::unique_ptr<VideoRenderJob> m_renderJob;  //!< A video being rendered (Render Video…).
    std::filesystem::path m_renderFile;           //!< Where it goes.
    RenderProgress m_renderProgress;              //!< How far it has got, for the render dialog.
    std::optional<RenderOutcome> m_renderOutcome; //!< How the last render ended.
    /// The export for web being written. Quitting waits for it, so no half-copied file is left
    /// behind.
    std::future<WrittenWebFolder> m_webExport;
    std::unique_ptr<WebFallbackRender> m_webFallback; //!< Its fallback clip being rendered.
    std::string m_webFallbackError;                   //!< Why the clip's render didn't start.
    std::unique_ptr<LivePreviewSession> m_livePreview; //!< Null: the live web preview is off.
    std::vector<std::future<void>> m_livePreviewEndings; //!< Stopped ones' threads finishing.
    double m_openRenderDialogSeconds{0.0};        //!< Set by File > Render Video…: open the dialog.
    bool m_fullscreen{false};                     //!< Only the visuals (Cmd+F).
    /// The visuals view entered macOS full screen, so leaving it leaves that too.
    bool m_nativeForFullscreen{false};
    float m_pinch{1.f}; //!< Trackpad pinch collected for this frame (1: none).
    StuckKeyWatch m_stuckKeys;
    /// The window has been in macOS full screen since the visuals view started.
    bool m_nativeSeen{false};
    bool m_menuBarHidden{false};
    GLuint m_readFbo{0};
    SpscRingBuffer<float> m_ring;
    std::vector<float> m_pcm = std::vector<float>(48000 * 2);
    io::AudioInput m_audio;
    // In this order: the output plays the player, which reads the cache's clips.
    io::AudioClipCache m_clips{kPlaybackRate};
    engine::TimelinePlayer m_player{kPlaybackRate};
    model::CueFollower m_cueFollower; //!< Where the playhead was last frame, for the scene cues.
    io::AudioOutput m_output{[this](std::span<float> stereo) { m_player.Render(stereo); }};
    std::unique_ptr<io::MidiInput> m_midi;

    /// The editor context's GPU zones (AppTrace.cpp). Released in Shutdown, on its context.
    profiler::GpuTimer m_editorGpu{"GPU: editor"};
    AppGraphArtist m_graphArtist{&m_editorGpu, [this] { WaitForFramesDrawnElsewhere(); }};
    double m_graph3DGpuMs{0.0};                  //!< Of the frame whose window is timed next.
    std::filesystem::path m_traceFile;           //!< Where the trace being recorded goes.
    std::optional<Clock::time_point> m_traceEnd; //!< When it stops; none: when the app quits.

    library::Library m_library;
    library::Favourites m_favourites;
    library::RecentlyUsed m_recent;
    library::Indexer m_indexer;
    thumbnails::ThumbnailService m_thumbnails;
    thumbnails::PreviewRenderer m_nodePreviews; //!< The canvas's node previews.
    std::set<std::string> m_availableTextures;
    uint64_t m_libraryVersion{0};
    bool m_libraryDirty{false};

    std::shared_ptr<files::BackgroundFileChecks> m_fileChecks;
    std::uint64_t m_fileChangesSeen{0}; //!< BackgroundFileChecks::Changes at the last FollowFiles.

    model::Document m_document;
    uint64_t m_syncedRevision{0};
    uint64_t m_showNumber{0}; //!< Goes up each time LoadDocument replaces the document.
    std::optional<model::Performance>
        m_syncedPerformance;       //!< What the last sync took; none: unknown.
    bool m_fullSyncPending{false}; //!< Value-only syncs since the last full one.
    int m_selectedScene{-1};
    bool m_editorView{false}; //!< The editor view is in the graph's place (GraphEditorView.cpp).
    std::vector<std::filesystem::path> m_droppedFiles;
    std::string m_windowTitle;
    std::vector<model::Issue> m_issues;
    MessageLog m_messages;

    std::deque<float> m_frameIntervals;
    std::deque<double> m_gpuWindow; //!< The live lane's GPU ms, last second.
    /// Live GPU ms sum and samples per scene (smoke summary).
    std::map<int, std::pair<double, long long>> m_gpuByScene;
    int m_gpuScene{-1};
    int m_gpuSettle{0};
    long long m_slowFrames{0};
    Clock::time_point m_lastFrame{};

    Clock::time_point m_smokeStart{};
    Clock::time_point m_smokeDeadline{};
    int m_smokeInputsPushed{0}; //!< Inputs PushInputWhenDue made so far.
    int m_smokeLastCut{-1};
    int m_smokeToggleStep{-1};
    /// Scene id -> the texture its video was detached from.
    std::map<std::string, std::string> m_smokeDetached;
    int m_smokeCuts{0};
    bool m_smokeDone{false};
    bool m_editorSnapshotTaken{false};
    int m_smokeEditStep{-1};
    long long m_smokeFramesDuringMenu{0};
    bool m_smokeMenuOpened{false}; //!< --smoke-menu-open has held up the frames.
    bool m_smokeHeldInput{false}; //!< --smoke-hold-input has clicked.
    int m_smokeDragFrames{0}; //!< Frames the scripted slider drag has edited; negative: logged.
    int m_smokeCanvasRefusals{0};
    /// When the last canvas edit ran (smoke seconds), until its held ticks are counted.
    double m_smokeCanvasEditAt{-1.0};
    long long m_smokeCanvasHeldBefore{0};
    long long m_smokeCanvasHeld{0};
    double m_smokeNextReport{0.0};
    std::mt19937 m_smokeRandom{12345};
    bool m_smokeOk{false};
    bool m_smokeRenderStarted{false};
    bool m_smokeExportStarted{false};
};

} // namespace gv::app

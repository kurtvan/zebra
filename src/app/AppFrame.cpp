// One frame of the app: window events, MIDI and cue triggers, the engine's tick, then drawing
// the editor or the fullscreen visuals, and the frame-time readouts.

#include "app/App.hpp"

#include "app/Help.hpp"
#include "app/macos/Menu.hpp"
#include "app/macos/Window.hpp"
#include "common/FitRect.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

#include <thread>
#include <utility>

namespace gv::app {

namespace {

// The editor window's GPU zones that draw it, also its GPU ms in the metrics.
constexpr const char* kImGuiDrawZone = "Editor: ImGui draw";
constexpr const char* kLetterboxZone = "Output: letterboxed picture";

} // namespace

void App::ReactToEvent(const SDL_Event& event, bool& running)
{
    NoteInputEvent(event);

    const bool windowEvent = event.type == SDL_WINDOWEVENT;
    const bool closing =
        event.type == SDL_QUIT || (windowEvent && event.window.event == SDL_WINDOWEVENT_CLOSE);
    if (closing)
    {
        if (ConfirmDiscardChanges())
            running = false;
        return;
    }

    if (event.type == SDL_DROPFILE)
        return TakeDroppedFile(event.drop.file);

    const bool movedScreen = windowEvent && event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED;
    if (movedScreen)
        return UpdateRenderSize();

    if (m_audio.HandleEvent(event))
        return AddMessage("The audio input was removed.");

    const bool escapeInFullscreen =
        event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && m_fullscreen;
    if (escapeInFullscreen)
        ToggleFullscreen();
}

/// A file dropped on the window from Finder, for the panel under the mouse to take this frame.
void App::TakeDroppedFile(char* file)
{
    if (!m_renderJob) // editing is locked while a video renders
        m_droppedFiles.emplace_back(file);

    SDL_free(file);
}

auto App::Frame(Shell& shell, int frame) -> bool
{
    RunMenuCommands();
    SyncFullscreen();
    FollowDisplays();
    m_pinch = TakePinch(); // collected while SDL pumped this frame's events
    LetGoOfStuckKeys();

    TriggerSceneFromMidi();
    CutToCuedScene();
    if (m_options.smoke)
        SmokeStep();

    ReloadThemeWhenChanged(frame);
    FollowFiles();
    TickEngineAndDrawWindow(shell);

    RecordFrameInterval();
    RecordLiveGpu();
    m_projectmGlObjects.ReadCounts();
    UpdateMenusAndTitle();
    UpdateLibrary(frame);
    SaveWhenDue(frame);
    FollowTrace();
    ReportFinishedWebExport();
    PublishLivePreview();
    return !m_smokeDone;
}

/// Releases a modifier whose release never reached the app, so it can't turn a scroll into a zoom.
void App::LetGoOfStuckKeys()
{
    const int held = ReadHeldModifiers(ReadMacOsModifierFlags());
    LetGoOfKeys(m_stuckKeys.FindStuckKeys(ReadBelievedModifiers(), held));
}

/// The window's frame is built first, then the engine ticks just in time for the next refresh
/// and its frame is shown on it: the audio and signals the tick reads are as fresh as they can
/// be. A video render ticks first, as its preview texture may go away when it ends.
void App::TickEngineAndDrawWindow(Shell& shell)
{
    if (m_renderJob)
    {
        const GLuint preview = TickEngine();
        ShowOnOutput(preview);
        return ShowWindowFrame(BuildWindowFrame(shell, preview), preview);
    }

    const WindowFrame frame = BuildWindowFrame(shell, m_engine.PresentedTexture());
    if (frame != WindowFrame::None)
        WaitToTickJustInTime();

    const GLuint presented = TickEngine();
    ShowOnOutput(presented);
    ShowWindowFrame(frame, presented);
}

/// Builds the editor's UI, or nothing when only the visuals show (fullscreen, or
/// --smoke-no-editor). Says what the window shows this frame.
auto App::BuildWindowFrame(Shell& shell, GLuint picture) -> WindowFrame
{
    if (m_options.smokeNoEditor)
        return WindowFrame::None;

    if (m_fullscreen)
        return WindowFrame::Fullscreen;

    BuildEditorFrame(shell, picture);
    return WindowFrame::Editor;
}

void App::ShowWindowFrame(WindowFrame frame, GLuint presented)
{
    switch (frame)
    {
        case WindowFrame::None:
            glFlush();
            return PaceSmoke();
        case WindowFrame::Fullscreen:
            return DrawFullscreen(presented);
        case WindowFrame::Editor:
            return PresentEditorFrame();
    }
}

/// Sleeps until the tick is due: as late as it can start and still have its frame ready to
/// swap before the next refresh (TickScheduler).
void App::WaitToTickJustInTime()
{
    const std::uint64_t refreshNs = m_windowSwap.NextFrameDueNs();
    const std::uint64_t startNs = m_tickScheduler.StartNs(refreshNs);

    if (startNs <= profiler::NowNs())
        return;

    GV_ZONE("Editor: wait to tick just in time");
    std::this_thread::sleep_until(Clock::time_point(std::chrono::nanoseconds(startNs)));
}

void App::ShowOnOutput(GLuint presented)
{
    m_windowSwap.PaceOnDisplay(m_liveOutput.CoveredDisplay());

    const bool showsEngine = m_engine.LiveScene() >= 0 && !m_renderJob;
    const long long tick = showsEngine ? m_engine.LastPresentedTick() : -1;
    m_liveOutput.Show({presented, m_engine.RenderWidth(), m_engine.RenderHeight(), tick});
}

/// Changed settings about once a second, and a recovery copy of unsaved changes every ~30 s.
void App::SaveWhenDue(int frame)
{
    if (m_settingsDirty && frame % 60 == 0)
        SaveSettings();

    const bool recoveryDue = frame % kRecoveryIntervalFrames == kRecoveryIntervalFrames - 1;
    if (recoveryDue)
        WriteRecovery();
}

/// The editor's UI for this frame, with `picture` behind the Graph. Drawn into the window later.
void App::BuildEditorFrame(Shell& shell, GLuint picture)
{
    KeepEditorBusyWhenAsked();

    profiler::RunInZone("Editor: ImGui new frame", [this] {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplSDL2_NewFrame();
        PointAtSmokeHelp();
        ImGui::NewFrame();
        StartHelp();
    });

    profiler::RunInZone("Editor: Shell", [&] {
        ShellState state = ShellStateForFrame(picture);
        shell.Draw(state, *this);
        m_document.ReleaseRetired();
        DrawHelp();
        RememberHelpWasOpened();
    });

    profiler::RunInZone("Editor: ImGui render", [] { ImGui::Render(); });
}

/// Someone who has opened help once doesn't need the status bar to tell them about it.
void App::RememberHelpWasOpened()
{
    if (m_settings.knowsHelp || !HelpIsShowing())
        return;

    m_settings.knowsHelp = true;
    m_settingsDirty = true;
}

auto App::ShellStateForFrame(GLuint presented) -> ShellState
{
    ShellState state;
    state.document = &m_document;
    state.showNumber = m_showNumber;
    state.selectedScene = &m_selectedScene;
    state.editorView = &m_editorView;
    state.nodeToSelect = std::exchange(m_options.smokeEditorView, {});
    state.droppedFiles = &m_droppedFiles;
    state.issues = &m_issues;
    state.webPreviewRefusals = m_livePreview ? &m_livePreview->Refusals() : nullptr;
    state.messages = &m_messages;
    state.settings = &m_settings;
    state.engine = &m_engine;
    state.output = &m_outputControl;
    state.displays = &m_displays;
    state.editorDisplay = m_editorDisplay;
    state.midi = m_midi.get();
    state.audio = &m_audio;
    state.timeline = &m_player;
    state.clips = &m_clips;
    state.video = &m_video;
    state.previews = &m_nodePreviews;
    state.graphArtist = &m_graphArtist;
    state.preview = presented;
    state.pinch = m_pinch;
    state.frameIntervalsMs = &m_frameIntervals;
    state.slowFrames = m_slowFrames;
    state.liveGpuMs = LiveGpuMs();
    state.hoverLibraryTiles = m_options.smokeLibrary;
    state.largestPicture = LargestPictureSize();

    AddLibrary(state);
    AddRenderProgress(state);
    return state;
}

void App::AddLibrary(ShellState& state)
{
    state.library = &m_library;
    state.favourites = &m_favourites;
    state.recent = &m_recent;
    state.availableTextures = &m_availableTextures;
    state.libraryVersion = m_libraryVersion;
    state.indexing = m_indexer.Running();
    state.indexProgress = m_indexer.Progress();
    state.thumbnails = &m_thumbnails;
}

void App::AddRenderProgress(ShellState& state)
{
    if (m_renderJob)
        m_renderProgress = m_renderJob->Progress();

    state.render = m_renderJob ? &m_renderProgress : nullptr;
    state.openRenderDialogSeconds = std::exchange(m_openRenderDialogSeconds, 0.0);
    state.renderOutcome = m_renderOutcome ? &*m_renderOutcome : nullptr;
}

auto App::LargestPictureSize() -> int
{
    GLint size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    return size;
}

void App::PresentEditorFrame()
{
    GV_ZONE("Editor: present");
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(m_editorWindow, &width, &height);
    WaitForFramesDrawnElsewhere();

    DrawImGuiIntoWindow(width, height);
    SnapshotEditorWhenDue(width, height);
    SwapAndCountFrame(m_editorFrames);
}

/// Draws ImGui's frame into the editor window's framebuffer.
void App::DrawImGuiIntoWindow(int width, int height)
{
    GV_ZONE("Editor: ImGui draw (GL)");
    GV_GPU_ZONE(&m_editorGpu, kImGuiDrawZone);

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.08f, 0.08f, 0.09f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

void App::SwapAndCountFrame(metrics::FrameClock& frames)
{
    const auto beforeSwap = Clock::now();
    const auto busy = std::chrono::duration<double, std::milli>(beforeSwap - m_lastSwap);
    NoteTickReady();

    m_windowSwap.WaitAndSwap();

    m_lastSwap = Clock::now();
    const auto shownAt = Clock::time_point(std::chrono::nanoseconds(m_windowSwap.ShownAtNs()));

    frames.EndFrameShownAt(busy.count(), shownAt);
    MeasureShownFrameLatency();
}

/// How long this frame's tick took to be ready to swap, for when the next one starts.
void App::NoteTickReady()
{
    const bool ticked = m_tickStartedNs != 0;
    if (!ticked)
        return;

    const std::uint64_t readyNs = profiler::NowNs();
    m_tickScheduler.NoteTickReady(static_cast<double>(readyNs - m_tickStartedNs) / 1e6);
    m_tickStartedNs = 0;
}

/// The editor GPU zones that draw (not the one waiting for the lanes' frames) are the window's
/// GPU ms in the metrics, every frame, whether or not a trace records.
void App::ReportEditorGpuToMetrics()
{
    m_editorGpu.SendResultsTo([this](const char* zone, std::uint64_t, double milliseconds) {
        if (zone == AppGraphArtist::kGpuZone)
            m_graph3DGpuMs = milliseconds;

        const bool drawsTheWindow = zone == kImGuiDrawZone || zone == kLetterboxZone;
        if (drawsTheWindow)
            m_editorGpuGauge.Set(milliseconds + std::exchange(m_graph3DGpuMs, 0.0));
    });
}

/// Makes the GPU (not this thread) wait: the CPU zone is the cost of asking, the GPU zone shows
/// how long the GPU waited for the lanes' and thumbnails' frames.
void App::WaitForFramesDrawnElsewhere()
{
    GV_ZONE("Editor: wait for preview and thumbnail fences");
    GV_GPU_ZONE(&m_editorGpu, "Editor: wait for preview and thumbnail fences");

    GLsync presented = m_engine.PresentFence();
    if (presented != nullptr)
        glWaitSync(presented, 0, GL_TIMEOUT_IGNORED);

    WaitForThumbnails();
}

/// The Library's: as above, only the GPU waits.
void App::WaitForThumbnails()
{
    GLsync previews = m_thumbnails.LatestFence();
    const bool previewsPending = previews != nullptr && glIsSync(previews);
    if (previewsPending)
        glWaitSync(previews, 0, GL_TIMEOUT_IGNORED);
}

void App::DrawFullscreen(GLuint presented)
{
    GV_ZONE("Output: fullscreen frame");
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(m_editorWindow, &width, &height);

    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);

    const bool hasPicture =
        presented != 0 && m_engine.RenderWidth() > 0 && m_engine.RenderHeight() > 0;

    if (hasPicture)
    {
        GV_GPU_ZONE(&m_editorGpu, kLetterboxZone);
        DrawLetterboxed(presented, width, height);
    }

    SwapAndCountFrame(m_liveOutput.IsOpen() ? m_editorFrames : m_outputFrames);
}

/// Copies the presented texture into the window's framebuffer, scaled to fit and centred.
void App::DrawLetterboxed(GLuint presented, int windowWidth, int windowHeight)
{
    const int textureWidth = m_engine.RenderWidth();
    const int textureHeight = m_engine.RenderHeight();
    if (m_readFbo == 0)
        gl::GenFramebuffers(1, &m_readFbo);

    const Rect fit = FitRect(textureWidth, textureHeight, windowWidth, windowHeight);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, presented, 0);
    glBlitFramebuffer(0, 0, textureWidth, textureHeight, fit.x, fit.y, fit.x + fit.width,
                      fit.y + fit.height, GL_COLOR_BUFFER_BIT, GL_LINEAR);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

void App::ToggleFullscreen()
{
    m_fullscreen = !m_fullscreen;
    m_editorFrames.Pause();
    m_outputFrames.Pause();

    const bool native = IsNativeFullscreen(m_editorWindow);
    if (m_fullscreen)
        EnterFullscreenVisuals(native);
    else
        LeaveFullscreenVisuals(native);

    SDL_ShowCursor(m_fullscreen ? SDL_DISABLE : SDL_ENABLE);
    GV_LOG_INFO(kLogCategory, "fullscreen visuals %s", m_fullscreen ? "on" : "off");
}

void App::EnterFullscreenVisuals(bool native)
{
    m_nativeForFullscreen = !native;
    m_nativeSeen = native;
    if (!native)
        ToggleNativeFullscreen(m_editorWindow);
}

void App::LeaveFullscreenVisuals(bool native)
{
    ForgetKeysPressedOverVisuals();

    SetMenuBarHidden(false);
    m_menuBarHidden = false;

    const bool startedFullscreen = m_nativeForFullscreen && native;
    if (startedFullscreen)
        ToggleNativeFullscreen(m_editorWindow);

    m_nativeForFullscreen = false;
}

/// Dear ImGui keeps the keys of the time the editor wasn't drawn. The Esc that ends fullscreen
/// would also take the 3D graph out of the group being looked at.
void App::ForgetKeysPressedOverVisuals() const
{
    if (!m_settings.graph3D)
        return;

    ImGui::GetIO().ClearEventsQueue();
    ImGui::GetIO().ClearInputKeys();
}

void App::SyncFullscreen()
{
    if (!m_fullscreen)
        return;

    const bool native = IsNativeFullscreen(m_editorWindow);
    const bool nativeLeftElsewhere = !native && m_nativeSeen;
    if (nativeLeftElsewhere)
    {
        m_nativeForFullscreen = false;
        ToggleFullscreen();
        return;
    }

    if (!native)
        return;

    m_nativeSeen = true;
    if (!m_menuBarHidden)
    {
        SetMenuBarHidden(true);
        m_menuBarHidden = true;
    }
}

void App::RecordFrameInterval()
{
    const auto now = Clock::now();
    const bool firstFrame = m_lastFrame.time_since_epoch().count() == 0;
    const auto last = std::exchange(m_lastFrame, now);
    if (firstFrame)
        return;

    const float ms = std::chrono::duration<float, std::milli>(now - last).count();
    m_frameIntervals.push_back(ms);
    if (m_frameIntervals.size() > kFrameHistory)
        m_frameIntervals.pop_front();
    if (ms > 25.f)
        m_slowFrames++;
}

void App::RecordLiveGpu()
{
    const int live = m_engine.LiveScene();
    const int lane = live >= 0 ? m_engine.Scene(live).lane : -1;
    if (live != m_gpuScene)
    {
        m_gpuScene = live;
        m_gpuSettle = kGpuSettleFrames;
        m_gpuWindow.clear();
    }

    const auto stats = m_engine.GetStats();
    const bool laneMeasured = lane >= 0 && lane < static_cast<int>(stats.laneGpuMs.size());
    if (!laneMeasured || m_gpuSettle-- > 0)
        return;

    const double ms = stats.laneGpuMs[static_cast<size_t>(lane)];
    m_gpuWindow.push_back(ms);
    if (m_gpuWindow.size() > kGpuWindowFrames)
        m_gpuWindow.pop_front();

    auto& [sumMs, samples] = m_gpuByScene[live];
    sumMs += ms;
    samples++;
}

auto App::LiveGpuMs() const -> double
{
    if (m_gpuWindow.empty())
        return -1.0;

    double sum = 0.0;
    for (double ms : m_gpuWindow)
        sum += ms;
    return sum / static_cast<double>(m_gpuWindow.size());
}

} // namespace gv::app

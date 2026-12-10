// One frame of the app: window events, MIDI and cue triggers, the engine's tick, then drawing
// the editor or the fullscreen visuals, and the frame-time readouts.

#include "app/App.hpp"

#include "app/macos/Menu.hpp"
#include "app/macos/Window.hpp"
#include "common/FitRect.hpp"
#include "common/log.hpp"

#include <imgui.h>
#include <imgui_impl_opengl3.h>
#include <imgui_impl_sdl2.h>

namespace gv::app {

void App::HandleEvent(const SDL_Event& event, bool& running)
{
    if (event.type == SDL_QUIT || (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_CLOSE))
    {
        if (ConfirmDiscardChanges())
            running = false;
    }
    else if (event.type == SDL_DROPFILE)
    {
        if (!m_renderJob) // editing is locked while a video renders
            m_droppedFiles.emplace_back(event.drop.file);
        SDL_free(event.drop.file);
    }
    else if (event.type == SDL_WINDOWEVENT && event.window.event == SDL_WINDOWEVENT_DISPLAY_CHANGED)
    {
        UpdateRenderSize(); // moved to another screen
    }
    else if (m_audio.HandleEvent(event))
    {
        AddMessage("The audio input was removed.");
    }
    else if (event.type == SDL_KEYDOWN && event.key.keysym.sym == SDLK_ESCAPE && m_fullscreen)
    {
        ToggleFullscreen();
    }
}

auto App::Frame(gv::app::Shell& shell, int frame) -> bool
{
    bool running = true;
    HandleMenuCommands(running);
    SyncFullscreen();
    m_pinch = gv::app::TakePinch(); // collected while SDL pumped this frame's events

    // MIDI scene triggers.
    if (auto value = m_midi->TakeSceneTrigger())
    {
        if (auto scene = m_document.Get().SceneForCc20(*value))
            Trigger(static_cast<int>(*scene));
        else
            GV_LOG_INFO(kLogCategory, "CC 20 = %d doesn't match any scene", *value);
    }

    CutToCuedScene();

    if (m_options.smoke)
    {
        SmokeStep();
    }

    // Audio: everything captured since the last frame.
    if (m_audio.Update())
        AddMessage(m_audio.IsOpen() ? "The audio input answered: sound is coming in now." : "The audio input couldn't be opened (see the log).");
    const size_t samples = m_ring.Read(m_pcm.data(), m_pcm.size());
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    m_video.SetCanvasSize(m_engine.RenderWidth(), m_engine.RenderHeight());
    const auto midiClock = m_midi->Clock();
    const gv::engine::ClockInput clock{midiClock.receiving, midiClock.running, midiClock.positionKnown, midiClock.pulses, midiClock.totalPulses};
    m_engine.SetClock(clock); // Tick moves the switchers on, then tells the video sources what to play
    m_engine.SetSampleRate(m_audio.SampleRate());
    GLuint presented = 0;
    if (m_renderJob)
    {
        presented = ContinueVideoRender(); // the live engine waits while a video renders
    }
    else
    {
        m_engineClock.Advance();
        const gv::engine::TrackAudio tracks{&m_document.Get().timeline, m_clips.Lookup(), kPlaybackRate, m_player.TakeHeard()};
        m_engine.Tick(m_engineClock, m_pcm.data(), samples / 2, m_settings.gain, &tracks);
        SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
        presented = m_engine.Present();
    }

    if (m_options.smokeNoEditor)
    {
        glFlush();
        PaceSmoke();
    }
    else if (m_fullscreen)
    {
        DrawFullscreen(presented);
    }
    else
    {
        DrawEditor(shell, presented);
    }

    RecordFrameInterval();
    RecordLiveGpu();
    UpdateChrome();
    UpdateLibrary(frame);
    if (m_settingsDirty && frame % 60 == 0)
    {
        SaveSettings();
    }
    if (frame % kRecoveryIntervalFrames == kRecoveryIntervalFrames - 1)
    {
        WriteRecovery();
    }
    return !m_smokeDone;
}

void App::DrawEditor(gv::app::Shell& shell, GLuint presented)
{
    ImGui_ImplOpenGL3_NewFrame();
    ImGui_ImplSDL2_NewFrame();
    ImGui::NewFrame();

    gv::app::ShellState state = ShellStateForFrame(presented);
    shell.Draw(state, *this);
    m_document.ReleaseRetired();

    ImGui::Render();
    PresentEditorFrame();
}

auto App::ShellStateForFrame(GLuint presented) -> gv::app::ShellState
{
    if (m_renderJob)
        m_renderProgress = m_renderJob->Progress();

    gv::app::ShellState state;
    state.document = &m_document;
    state.selectedScene = &m_selectedScene;
    state.droppedFiles = &m_droppedFiles;
    state.issues = &m_issues;
    state.messages = &m_messages;
    state.settings = &m_settings;
    state.engine = &m_engine;
    state.midi = m_midi.get();
    state.audio = &m_audio;
    state.timeline = &m_player;
    state.clips = &m_clips;
    state.video = &m_video;
    state.library = &m_library;
    state.favourites = &m_favourites;
    state.recent = &m_recent;
    state.availableTextures = &m_availableTextures;
    state.libraryVersion = m_libraryVersion;
    state.indexing = m_indexer.Running();
    state.indexProgress = m_indexer.Progress();
    state.thumbnails = &m_thumbnails;
    state.preview = presented;
    state.pinch = m_pinch;
    state.frameIntervalsMs = &m_frameIntervals;
    state.slowFrames = m_slowFrames;
    state.liveGpuMs = LiveGpuMs();
    state.render = m_renderJob ? &m_renderProgress : nullptr;
    state.openRenderDialogSeconds = std::exchange(m_openRenderDialogSeconds, 0.0);
    state.renderOutcome = m_renderOutcome ? &*m_renderOutcome : nullptr;
    state.largestPicture = LargestPictureSize();
    return state;
}

auto App::LargestPictureSize() -> int
{
    GLint size = 0;
    glGetIntegerv(GL_MAX_TEXTURE_SIZE, &size);
    return size;
}

void App::PresentEditorFrame()
{
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(m_editorWindow, &width, &height);
    WaitForFramesDrawnElsewhere();

    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.08f, 0.08f, 0.09f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

    SnapshotEditorWhenDue(width, height);
    SDL_GL_SwapWindow(m_editorWindow);

    if (m_options.smoke)
        PaceSmoke(); // hidden windows don't wait for vsync
}

void App::WaitForFramesDrawnElsewhere()
{
    GLsync presented = m_engine.PresentFence();
    if (presented != nullptr)
        glWaitSync(presented, 0, GL_TIMEOUT_IGNORED);

    GLsync previews = m_thumbnails.LatestFence();
    const bool previewsPending = previews != nullptr && glIsSync(previews);
    if (previewsPending)
        glWaitSync(previews, 0, GL_TIMEOUT_IGNORED);
}

void App::DrawFullscreen(GLuint presented)
{
    int width = 0;
    int height = 0;
    SDL_GL_GetDrawableSize(m_editorWindow, &width, &height);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
    glViewport(0, 0, width, height);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);

    const int textureWidth = m_engine.RenderWidth();
    const int textureHeight = m_engine.RenderHeight();
    if (presented != 0 && textureWidth > 0 && textureHeight > 0)
    {
        if (m_readFbo == 0)
            glGenFramebuffers(1, &m_readFbo);
        const gv::Rect fit = gv::FitRect(textureWidth, textureHeight, width, height);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
        glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, presented, 0);
        glBlitFramebuffer(0, 0, textureWidth, textureHeight, fit.x, fit.y, fit.x + fit.width, fit.y + fit.height, GL_COLOR_BUFFER_BIT,
                          GL_LINEAR);
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    }
    SDL_GL_SwapWindow(m_editorWindow);
}

void App::ToggleFullscreen()
{
    m_fullscreen = !m_fullscreen;
    const bool native = gv::app::IsNativeFullscreen(m_editorWindow);
    if (m_fullscreen)
    {
        m_nativeForFullscreen = !native;
        m_nativeSeen = native;
        if (!native)
            gv::app::ToggleNativeFullscreen(m_editorWindow);
    }
    else
    {
        gv::app::SetMenuBarHidden(false);
        m_menuBarHidden = false;
        if (m_nativeForFullscreen && native)
            gv::app::ToggleNativeFullscreen(m_editorWindow);
        m_nativeForFullscreen = false;
    }
    SDL_ShowCursor(m_fullscreen ? SDL_DISABLE : SDL_ENABLE);
    GV_LOG_INFO(kLogCategory, "fullscreen visuals %s", m_fullscreen ? "on" : "off");
}

void App::SyncFullscreen()
{
    if (!m_fullscreen)
        return;
    const bool native = gv::app::IsNativeFullscreen(m_editorWindow);
    if (native && !m_menuBarHidden)
    {
        gv::app::SetMenuBarHidden(true);
        m_menuBarHidden = true;
    }
    if (native)
        m_nativeSeen = true;
    else if (m_nativeSeen)
    {
        m_nativeForFullscreen = false;
        ToggleFullscreen();
    }
}

void App::RecordFrameInterval()
{
    const auto now = Clock::now();
    if (m_lastFrame.time_since_epoch().count() != 0)
    {
        const float ms = std::chrono::duration<float, std::milli>(now - m_lastFrame).count();
        m_frameIntervals.push_back(ms);
        if (m_frameIntervals.size() > kFrameHistory)
            m_frameIntervals.pop_front();
        if (ms > 25.f)
            m_slowFrames++;
    }
    m_lastFrame = now;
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
    if (lane < 0 || lane >= static_cast<int>(stats.laneGpuMs.size()) || m_gpuSettle-- > 0)
        return;
    const double ms = stats.laneGpuMs[static_cast<size_t>(lane)];
    m_gpuWindow.push_back(ms);
    if (m_gpuWindow.size() > kGpuWindowFrames)
        m_gpuWindow.pop_front();
    auto& total = m_gpuByScene[live];
    total.first += ms;
    total.second++;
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

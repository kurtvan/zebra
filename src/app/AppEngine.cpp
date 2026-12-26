// Wiring the engine to the rest: each frame's tick (audio in, the MIDI clock, the timeline),
// scene triggers from the UI, MIDI and the timeline's cues, the audio and MIDI devices, the
// render size, and handing edits to the engine.

#include "app/App.hpp"

#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/metrics/Metrics.hpp"
#include "model/EditKind.hpp"

namespace gv::app {

namespace {

/// The MIDI clock as the engine reads it.
auto ClockInputOf(const io::ClockState& clock) -> engine::ClockInput
{
    return engine::ClockInput{
        clock.receiving, clock.running,     clock.positionKnown,
        clock.pulses,    clock.totalPulses, clock.bpm,
    };
}

} // namespace

auto App::TickEngine() -> GLuint
{
    GV_ZONE("Editor: engine tick");
    TellAudioInputNews();
    const size_t samples = m_ring.Read(m_pcm.data(), m_pcm.size());

    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    m_video.SetCanvasSize(m_engine.RenderWidth(), m_engine.RenderHeight());
    // Tick moves the switchers on, then tells the video sources what to play.
    m_engine.SetClock(ClockInputOf(m_midi->Clock()));
    m_engine.SetSampleRate(m_audio.SampleRate());

    if (m_renderJob)
        return ContinueVideoRender(); // the live engine waits while a video renders

    m_tickStartedNs = profiler::NowNs();
    m_engineClock.Advance();
    const engine::TrackAudio tracks{
        &m_document.Get().timeline,
        m_clips.Lookup(),
        kPlaybackRate,
        m_player.TakeHeard(),
    };
    m_engine.Tick(m_engineClock, m_pcm.data(), samples / 2, m_settings.gain, &tracks,
                  m_audio.NewestSamplesNs());

    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    const auto frameDue =
        Clock::time_point(std::chrono::nanoseconds(m_windowSwap.NextFrameDueNs()));
    return m_engine.Present(frameDue);
}

/// Says when an audio input that was slow to open answers at last, or fails.
void App::TellAudioInputNews()
{
    if (!m_audio.Update())
        return;

    if (m_audio.IsOpen())
        AddMessage("The audio input answered: sound is coming in now.");
    else
        AddMessage("The audio input couldn't be opened (see the log).");
}

void App::SetAudioDevice(const std::string& deviceName)
{
    m_settings.audioDevice = deviceName;
    const bool opened = m_audio.Open(deviceName);
    if (!opened)
        TellAudioInputNotOpen(deviceName);

    SaveSettings();
}

/// The input is slow to answer (it may still come in), or it couldn't be opened.
void App::TellAudioInputNotOpen(const std::string& deviceName)
{
    if (m_audio.IsOpening())
        AddMessage(kAudioSlowMessage);
    else
        AddMessage("Could not open audio input \"" + deviceName + "\".");
}

void App::SetAudioOutput(const std::string& deviceName)
{
    m_settings.audioOutput = deviceName;
    SaveSettings();

    const bool reopenFailed = m_output.IsOpen() && !m_output.Open(deviceName, kPlaybackRate);
    if (reopenFailed)
        AddMessage("Could not open audio output \"" + deviceName + "\".");
}

void App::PlayTimeline(bool play)
{
    if (!play)
        return m_player.Pause();

    // The speakers open on the first play, so a show that never plays its timeline never
    // opens them.
    const bool speakersReady =
        m_output.IsOpen() || m_output.Open(m_settings.audioOutput, kPlaybackRate);
    if (!speakersReady)
    {
        AddMessage("Could not open the audio output, so the timeline can't play.");
        return;
    }

    m_player.Play();
}

void App::SetMidiChannel(int channel)
{
    m_settings.midiChannel = channel;
    m_midi->SetChannel(channel);
    SaveSettings();
}

void App::Trigger(int scene)
{
    const auto& scenes = m_document.Get().scenes;
    const bool sceneExists = scene >= 0 && scene < static_cast<int>(scenes.size());
    const int entry = sceneExists ? scenes[static_cast<size_t>(scene)].StartEntry() : 0;

    m_video.OnTrigger(scene, entry, m_engine.LiveScene());
    m_engine.Trigger(scene);
}

void App::TriggerItem(int scene, int item)
{
    m_video.OnTrigger(scene, item, m_engine.LiveScene()); // restarts only when entering a scene
    m_engine.TriggerItem(scene, item);
}

void App::ToggleSwitcherHold(int scene, const std::string& switcherId, int input)
{
    m_engine.ToggleSwitcherHold(scene, switcherId, input);
}

void App::ResumeSwitcher(int scene, const std::string& switcherId)
{
    m_engine.ResumeSwitcher(scene, switcherId);
}

void App::GoLiveOnInput(int scene, const std::string& switcherId, int input)
{
    const auto& scenes = m_document.Get().scenes;
    const bool sceneExists = scene >= 0 && scene < static_cast<int>(scenes.size());
    if (!sceneExists)
        return;

    // A preset switcher's input is a preset entry: go live on it, as from the Scenes list.
    const auto& target = scenes[static_cast<size_t>(scene)];
    const bool switchesPresets = switcherId == target.viewportSwitcher;
    const int entry = switchesPresets ? target.EntryOfInput(input) : -1;
    if (entry >= 0)
        TriggerItem(scene, entry);
}

void App::ResetShader(int scene, const std::string& nodeId)
{
    m_engine.ResetShader(scene, nodeId);
}

/// MIDI CC 20 picks a scene by its CC value.
void App::TriggerSceneFromMidi()
{
    const auto value = m_midi->TakeSceneTrigger();
    if (!value)
        return;

    m_latency.NoteMidiCut(m_midi->SceneTriggerArrivedNs());

    const auto scene = m_document.Get().SceneForCc20(*value);
    if (!scene)
    {
        GV_LOG_INFO(kLogCategory, "CC 20 = %d doesn't match any scene", *value);
        return;
    }

    Trigger(static_cast<int>(*scene));
}

void App::CutToCuedScene()
{
    const auto& performance = m_document.Get();
    const std::string cued = model::FollowCues(performance.timeline, m_cueFollower,
                                               m_player.Playing(), m_player.Seconds());

    const int scene = cued.empty() ? -1 : performance.SceneIndex(cued);
    const bool cuedSceneIsNew = scene >= 0 && scene != m_engine.LiveScene();
    if (cuedSceneIsNew)
        Trigger(scene);
}

void App::UpdateRenderSize()
{
    const auto& canvas = m_document.Get().canvas;
    if (!canvas.matchScreen)
        return m_engine.SetRenderSize(canvas.width, canvas.height);

    const auto screen = SizeToMatch();
    if (!screen)
        return;

    auto [width, height] = *screen;
    if (width > kMaxRenderWidth)
    {
        height = static_cast<int>(static_cast<double>(height) * kMaxRenderWidth / width);
        width = kMaxRenderWidth;
    }
    m_engine.SetRenderSize(width, height);
}

auto App::SizeToMatch() const -> std::optional<std::pair<int, int>>
{
    const auto& output = m_outputControl.Covered();

    if (output)
        return std::pair{output->width, output->height};

    return ScreenPixelSize();
}

auto App::ScreenPixelSize() const -> std::optional<std::pair<int, int>>
{
    const int display = SDL_GetWindowDisplayIndex(m_editorWindow);
    SDL_DisplayMode mode{};
    const bool modeKnown = display >= 0 && SDL_GetDesktopDisplayMode(display, &mode) == 0;
    if (!modeKnown)
        return std::nullopt;

    // Desktop modes are in points; scale by the window's pixel density to get the screen's pixels.
    int windowWidth = 0;
    int windowHeight = 0;
    int drawableWidth = 0;
    int drawableHeight = 0;
    SDL_GetWindowSize(m_editorWindow, &windowWidth, &windowHeight);
    SDL_GL_GetDrawableSize(m_editorWindow, &drawableWidth, &drawableHeight);

    const double density = windowWidth > 0 ? static_cast<double>(drawableWidth) / windowWidth : 1.0;
    return std::pair{static_cast<int>(mode.w * density), static_cast<int>(mode.h * density)};
}

void App::SyncTimeline()
{
    const auto& timeline = m_document.Get().timeline;
    m_clips.Request(timeline);
    m_player.SetTimeline(timeline, m_clips.LockFreeLookup());
}

void App::FollowFiles()
{
    const std::uint64_t changes = m_fileChecks->Changes();

    if (changes == m_fileChangesSeen)
        return;

    m_fileChangesSeen = changes;

    if (m_document.CheckFilesAgain())
        SyncEngine();
}

void App::SyncEngine(bool duringDrag)
{
    const bool changed = m_document.Revision() != m_syncedRevision;
    if (!changed && !m_fullSyncPending)
        return;

    const model::Performance& edited = m_document.Get();
    const bool onlyValuesChanged =
        duringDrag && m_syncedPerformance && model::IsValueOnlyEdit(*m_syncedPerformance, edited);

    m_syncedRevision = m_document.Revision();
    m_syncedPerformance = edited;

    if (onlyValuesChanged)
        return SyncEngineValues();

    SyncEngineFully();
}

void App::SyncEngineValues()
{
    GV_ZONE("Editor: sync values");
    m_fullSyncPending = true; // the drag's last edit gets the full sync (EndEdit)

    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    m_engine.UpdatePerformance(m_document.Get());
}

void App::SyncEngineFully()
{
    GV_ZONE("Editor: sync engine");
    m_fullSyncPending = false;
    metrics::CountEvent(metrics::Event::EngineSync);

    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    UpdateRenderSize(); // the canvas may have been edited (or undone)
    m_video.Load(m_document.Get());
    m_engine.UpdatePerformance(m_document.Get());
    SyncTimeline();
    m_issues = model::Validate(m_document.Get());
}

} // namespace gv::app

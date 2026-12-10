// Wiring the engine to the rest: scene triggers, audio and MIDI devices, the timeline's
// playback and scene cues, the render size, and handing edits to the engine.

#include "app/App.hpp"

namespace gv::app {

void App::SetAudioDevice(const std::string& deviceName)
{
    m_settings.audioDevice = deviceName;
    if (!m_audio.Open(deviceName))
        AddMessage(m_audio.IsOpening() ? std::string(kAudioSlowMessage) : "Could not open audio input \"" + deviceName + "\".");
    SaveSettings();
}

void App::SetAudioOutput(const std::string& deviceName)
{
    m_settings.audioOutput = deviceName;
    SaveSettings();
    if (m_output.IsOpen() && !m_output.Open(deviceName, kPlaybackRate))
        AddMessage("Could not open audio output \"" + deviceName + "\".");
}

void App::PlayTimeline(bool play)
{
    // The speakers open on the first play, so a show that never plays its timeline never opens them.
    if (play && !m_output.IsOpen() && !m_output.Open(m_settings.audioOutput, kPlaybackRate))
    {
        AddMessage("Could not open the audio output, so the timeline can't play.");
        return;
    }
    if (play)
        m_player.Play();
    else
        m_player.Pause();
}

void App::SetMidiChannel(int channel)
{
    m_settings.midiChannel = channel;
    m_midi->SetChannel(channel);
    SaveSettings();
}

void App::Trigger(int scene)
{
    m_video.OnTrigger(scene, 0, m_engine.LiveScene());
    m_engine.Trigger(scene);
}

void App::TriggerItem(int scene, int item)
{
    m_video.OnTrigger(scene, item, m_engine.LiveScene()); // only restarts when entering another scene
    m_engine.TriggerItem(scene, item);
}

void App::JumpSwitcher(int scene, const std::string& switcherId, int input)
{
    const auto& scenes = m_document.Get().scenes;
    if (scene < 0 || scene >= static_cast<int>(scenes.size()))
        return;
    const auto& target = scenes[static_cast<size_t>(scene)];
    if (switcherId == target.viewportSwitcher)
    {
        // A preset switcher's input is a preset entry: go live on it, as from the Scenes list.
        if (const int entry = target.EntryOfInput(input); entry >= 0)
            TriggerItem(scene, entry);
        return;
    }
    m_engine.JumpVideo(scene, switcherId, input);
}

void App::ResetShader(int scene, const std::string& nodeId)
{
    m_engine.ResetShader(scene, nodeId);
}

void App::CutToCuedScene()
{
    const auto& performance = m_document.Get();
    const std::string cued = gv::model::FollowCues(performance.timeline, m_cueFollower, m_player.Playing(), m_player.Seconds());
    const int scene = cued.empty() ? -1 : performance.SceneIndex(cued);
    if (scene >= 0 && scene != m_engine.LiveScene())
        Trigger(scene);
}

void App::UpdateRenderSize()
{
    if (const auto& canvas = m_document.Get().canvas; !canvas.matchScreen)
    {
        m_engine.SetRenderSize(canvas.width, canvas.height);
        return;
    }
    const int display = SDL_GetWindowDisplayIndex(m_editorWindow);
    SDL_DisplayMode mode{};
    if (display < 0 || SDL_GetDesktopDisplayMode(display, &mode) != 0)
    {
        return;
    }
    // Desktop modes are in points; scale by the window's pixel density to get the screen's pixels.
    int windowWidth = 0;
    int windowHeight = 0;
    int drawableWidth = 0;
    int drawableHeight = 0;
    SDL_GetWindowSize(m_editorWindow, &windowWidth, &windowHeight);
    SDL_GL_GetDrawableSize(m_editorWindow, &drawableWidth, &drawableHeight);
    const double density = windowWidth > 0 ? static_cast<double>(drawableWidth) / windowWidth : 1.0;
    int width = static_cast<int>(mode.w * density);
    int height = static_cast<int>(mode.h * density);
    if (width > kMaxRenderWidth)
    {
        height = static_cast<int>(static_cast<double>(height) * kMaxRenderWidth / width);
        width = kMaxRenderWidth;
    }
    m_engine.SetRenderSize(width, height);
}

void App::SyncTimeline()
{
    const auto& timeline = m_document.Get().timeline;
    m_clips.Request(timeline);
    m_player.SetTimeline(timeline, m_clips.LockFreeLookup());
}

void App::SyncEngine()
{
    if (m_document.Revision() == m_syncedRevision)
        return;
    m_syncedRevision = m_document.Revision();
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    UpdateRenderSize(); // the canvas may have been edited (or undone)
    m_video.Load(m_document.Get());
    m_engine.UpdatePerformance(m_document.Get());
    SyncTimeline();
    m_issues = gv::model::Validate(m_document.Get());
}

} // namespace gv::app

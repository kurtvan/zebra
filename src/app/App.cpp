// The App's startup and shutdown: settings, the engine, devices and the show it opens first,
// and the Messages pane. The rest of the App is split across App*.cpp by job (see App.hpp).

#include "app/App.hpp"

#include "app/macos/Menu.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"

namespace gv::app {

App::App(SDL_Window* editorWindow, SDL_GLContext editorContext, AppOptions options)
    : m_editorWindow(editorWindow)
    , m_editorContext(editorContext)
    , m_options(std::move(options))
    , m_ring(48000 * 2)
    , m_audio(m_ring)
{
}

auto App::Initialize() -> bool
{
    m_settingsFile = gv::paths::ApplicationSupportDir() / "settings.json";
    m_settings = gv::app::Settings::Load(m_settingsFile);
    if (m_options.smoke)
        m_settings.panes = {}; // smoke runs show the default layout, whatever the user collapsed
    if (m_options.smokeFocus)
        m_settings.panes.ToggleFocus();

    if (!m_engine.Start(kLanes, gv::engine::PoolConfig{kLanes, 1, 3}))
    {
        return false;
    }
    m_engine.SetVideoProvider(&m_video);
    {
        std::vector<std::string> texturePaths;
        for (const auto& path : m_settings.texturePaths)
            texturePaths.push_back(path.string());
        if (!m_thumbnails.Start(gv::paths::ApplicationSupportDir() / "thumbnails", texturePaths))
            AddMessage("Preset previews are unavailable (see the log).");
    }
    ApplyTexturePaths();

    m_midi = gv::io::CreateMidiInput();
    m_midi->SetChannel(m_settings.midiChannel);

    if (!m_audio.Open(m_settings.audioDevice) && !m_audio.IsOpening() && !m_settings.audioDevice.empty())
    {
        AddMessage("Audio input \"" + m_settings.audioDevice + "\" isn't available; using the system default.");
        m_audio.Open("");
    }
    if (m_audio.IsOpening())
        AddMessage(kAudioSlowMessage);

    UpdateRenderSize();
    gv::app::SetRecentFiles(m_settings.recentPerformances);
    InitializeLibrary();

    // A launch starts on a blank show (File > Open Recent has the last ones); crash recovery below still
    // brings back unsaved changes.
    if (m_options.performance)
        OpenPerformance(*m_options.performance);
    else
        LoadDocument(gv::model::Document());
    if (!m_options.smoke || m_options.smokeRecover)
        RestoreRecovery();
    return true;
}

void App::Shutdown()
{
    SaveSettings();
    SaveLibrary();
    if (!m_document.IsDirty())
        DeleteRecovery();
    m_thumbnails.Stop();
    m_audio.Close();
    m_output.Close();
    m_midi.reset();
    m_engine.Shutdown();
}

void App::SettingsChanged()
{
    m_settingsDirty = true;
}

void App::SaveSettings()
{
    if (m_options.smoke)
        return;
    if (auto error = m_settings.Save(m_settingsFile); !error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());
    m_settingsDirty = false;
}

void App::AddMessage(std::string message)
{
    GV_LOG_INFO(kLogCategory, "%s", message.c_str());
    m_messages.push_back(std::move(message));
    if (m_messages.size() > kMaxMessages)
        m_messages.pop_front();
}

} // namespace gv::app

// The App's startup and shutdown: settings, the engine, devices and the show it opens first,
// and the Messages pane. The rest of the App is split across App*.cpp by job (see App.hpp).

#include "app/App.hpp"

#include "app/macos/Menu.hpp"
#include "app/macos/Window.hpp"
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
    m_fileChecks = std::make_shared<files::BackgroundFileChecks>();
    files::UseBackgroundChecks(m_fileChecks);

    LoadSettings();
    LoadTheme();
    StartMetrics();

    if (!m_engine.Start(kLanes, engine::PoolConfig{kLanes, 1, 3}))
        return false;

    m_engine.SetVideoProvider(&m_video);
    StartThumbnails();
    ApplyTexturePaths();

    m_midi = io::CreateMidiInput();
    m_midi->SetChannel(m_settings.midiChannel);
    OpenAudioInput();

    UpdateRenderSize();
    SetRecentFiles(m_settings.recentPerformances);
    InitializeLibrary();

    OpenFirstShow();
    StartTraceFromOptions();
    m_outputControl.TurnOn(m_options.smokeOutput);
    RunWhileMacOsHoldsTheMainThread([this] { KeepOutputMoving(); });
    return true;
}

void App::LoadSettings()
{
    m_settingsFile = paths::ApplicationSupportDir() / "settings.json";
    m_settings = Settings::Load(m_settingsFile);

    if (m_options.smoke)
        m_settings.panes = {}; // smoke runs show the default layout, whatever the user collapsed
    if (m_options.smokeFocus)
        m_settings.panes.ToggleFocus();

    m_editorView = !m_options.smokeEditorView.empty();
}

/// Fps, GPU, CPU, memory and GL counts once a second: the log's perf line, and --perf-metrics.
void App::StartMetrics()
{
    ReportEditorGpuToMetrics();

    metrics::SamplerSettings settings;
    settings.logEverySeconds = m_options.perfLogSeconds;
    settings.metricsFile = m_options.perfMetrics;
    m_metrics.Start(std::move(settings));
}

void App::StartThumbnails()
{
    std::vector<std::string> texturePaths;
    for (const auto& path : m_settings.texturePaths)
        texturePaths.push_back(path.string());

    const auto folder = paths::ApplicationSupportDir() / "thumbnails";
    if (!m_thumbnails.Start(folder, texturePaths))
        AddMessage("Preset previews are unavailable (see the log).");

    if (!m_nodePreviews.Start())
        AddMessage("Node previews are unavailable (see the log).");
}

/// Opens the input the settings name, or the system default if that one is gone.
void App::OpenAudioInput()
{
    if (m_options.smokeAudio)
        return m_audio.PlayTestBeat();

    const std::string& device = m_settings.audioDevice;
    const bool opened = m_audio.Open(device);
    const bool deviceIsGone = !opened && !m_audio.IsOpening() && !device.empty();
    if (deviceIsGone)
    {
        AddMessage("Audio input \"" + device + "\" isn't available; using the system default.");
        m_audio.Open("");
    }

    if (m_audio.IsOpening())
        AddMessage(kAudioSlowMessage);
}

/// A launch starts on a blank show (File > Open Recent has the last ones); crash recovery still
/// brings back unsaved changes.
void App::OpenFirstShow()
{
    if (m_options.performance)
        OpenPerformance(*m_options.performance);
    else
        LoadDocument(model::Document());

    const bool recovers = !m_options.smoke || m_options.smokeRecover;
    if (recovers)
        RestoreRecovery();
}

void App::Shutdown()
{
    RunWhileMacOsHoldsTheMainThread({});
    FinishTrace();
    m_graphArtist.Release();
    m_editorGpu.Release();
    SaveSettings();
    SaveLibrary();
    if (!m_document.IsDirty())
        DeleteRecovery();

    m_thumbnails.Stop();
    m_nodePreviews.Stop();
    m_audio.Close();
    m_output.Close();
    m_midi.reset();
    m_livePreview.reset();
    m_webFallback.reset(); // stops a fallback clip's render and deletes its partial file
    m_liveOutput.Shutdown();
    m_engine.Shutdown();
    m_metrics.Stop();
    files::UseBackgroundChecks(nullptr);
}

void App::SettingsChanged()
{
    m_settingsDirty = true;
}

void App::SaveSettings()
{
    if (m_options.smoke)
        return;

    const auto error = m_settings.Save(m_settingsFile);
    if (!error.empty())
        GV_LOG_ERROR(kLogCategory, "%s", error.c_str());

    m_settingsDirty = false;
}

void App::AddMessage(std::string message)
{
    GV_LOG_INFO(kLogCategory, "%s", message.c_str());
    m_messages.Add(std::move(message));
}

} // namespace gv::app

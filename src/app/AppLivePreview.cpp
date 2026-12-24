// View > Live Web Preview: serves the scene being edited to the web player in a browser, live
// (LivePreviewSession), on this Mac or, if asked, to every device on the local network.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "common/Profiler.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "io/WebPresetConverter.hpp"

namespace gv::app {

void App::ToggleLivePreview()
{
    if (m_livePreview)
    {
        StopLivePreview();
        return AddMessage("Live web preview off.");
    }

    if (StartLivePreview())
        OpenInBrowser(m_livePreview->Address());
}

void App::ToggleLivePreviewNetwork()
{
    m_settings.livePreviewOnNetwork = !m_settings.livePreviewOnNetwork;
    m_settingsDirty = true;

    // Who a server answers is settled when it starts. Its pages reconnect by themselves.
    if (!m_livePreview)
        return;

    StopLivePreview();
    StartLivePreview();
}

auto App::StartLivePreview() -> bool
{
    const auto bundles = paths::ResourcesDir() / "web";
    const auto player = bundles / model::kWebPlayerScriptName;
    if (!std::filesystem::exists(player))
    {
        AddMessage("This build of Zebra has no web player for the live preview (build it with "
                   "Node.js installed).");
        return false;
    }

    io::LiveServerOptions options;
    options.port = m_options.smoke ? 0 : io::kLivePreviewPort;
    options.onNetwork = m_settings.livePreviewOnNetwork;
    options.playerScript = player;
    options.convertPreset =
        io::MakePresetConverterForAnyThread(bundles / io::kWebPresetConverterName);

    std::string error;
    auto server = io::LivePreviewServer::Start(std::move(options), error);
    if (!server)
    {
        AddMessage("Couldn't start the live web preview: " + error + ".");
        return false;
    }

    m_livePreview = std::make_unique<LivePreviewSession>(std::move(server));
    PublishLivePreview(); // Before the browser asks for it.
    AddMessage(DescribeLivePreview());
    return true;
}

auto App::DescribeLivePreview() const -> std::string
{
    const auto address = m_livePreview->Address();
    if (!m_settings.livePreviewOnNetwork)
        return "Live web preview: " + address;

    const auto onNetwork = m_livePreview->NetworkAddress();
    if (onNetwork.empty())
        return "Live web preview: " + address + " (this Mac isn't on a network).";
    return "Live web preview: " + address + ", and on other devices " + onNetwork;
}

void App::StopLivePreview()
{
    m_livePreview->StopListening();

    // A preset may still be converting, and the visuals must not stop for it.
    // Every ending is kept, as replacing a std::async future waits for it.
    m_livePreviewEndings.push_back(std::async(
        std::launch::async, [ending = std::move(m_livePreview)]() mutable { ending.reset(); }));
}

void App::PublishLivePreview()
{
    if (!m_livePreview)
        return;

    GV_ZONE("Editor: live web preview");
    m_livePreview->PublishWhenChanged(m_document, m_selectedScene, Clock::now());
}

auto App::SmokeLivePreviewPassed() const -> bool
{
    if (!m_options.smokeLivePreview)
        return true;

    if (!m_livePreview)
        return false;

    const bool served = m_livePreview->ServesItsScene();
    GV_LOG_INFO(kLogCategory, "smoke: live web preview %s", served ? "served" : "NOT served");
    return served;
}

} // namespace gv::app

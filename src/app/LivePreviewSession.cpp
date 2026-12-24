// Publishing the edited scene to the live web preview's server. See LivePreviewSession.hpp.

#include "app/LivePreviewSession.hpp"

#include <arpa/inet.h>
#include <ifaddrs.h>
#include <netinet/in.h>
#include <string_view>

namespace gv::app {

namespace {

/// Different each time the preview starts, so a page left open notices and loads the scene again.
auto MakeSessionName() -> std::string
{
    return std::to_string(std::chrono::system_clock::now().time_since_epoch().count());
}

/// This Mac's address on the local network ("192.168.1.20"), or empty if it isn't on one.
auto FindNetworkAddress() -> std::string
{
    ifaddrs* all = nullptr;
    if (getifaddrs(&all) != 0)
        return "";

    std::string found;
    for (const ifaddrs* each = all; each != nullptr && found.empty(); each = each->ifa_next)
    {
        // Wi-Fi and Ethernet are "en" and a number; the rest are VPNs, AirDrop and the like.
        const bool isNetwork = std::string(each->ifa_name).starts_with("en");
        const bool isIpv4 = each->ifa_addr != nullptr && each->ifa_addr->sa_family == AF_INET;
        if (!isNetwork || !isIpv4)
            continue;

        char text[INET_ADDRSTRLEN] = "";
        const auto* address = reinterpret_cast<const sockaddr_in*>(each->ifa_addr);
        inet_ntop(AF_INET, &address->sin_addr, text, sizeof text);
        // An adapter nobody answered (USB, Thunderbolt) gives itself an address phones can't reach.
        const bool isSelfAssigned = std::string_view(text).starts_with("169.254.");
        if (!isSelfAssigned)
            found = text;
    }
    freeifaddrs(all);
    return found;
}

} // namespace

LivePreviewSession::LivePreviewSession(std::unique_ptr<io::LivePreviewServer> server)
    : m_server(std::move(server))
    , m_feed(MakeSessionName())
{
}

void LivePreviewSession::PublishWhenChanged(const model::Document& document,
                                            int scene,
                                            TimePoint now)
{
    const auto& scenes = document.Get().scenes;
    const bool hasScene = scene >= 0 && scene < static_cast<int>(scenes.size());
    if (!hasScene)
        return;

    const std::string& id = scenes[static_cast<size_t>(scene)].id;
    const bool isPublished = id == m_publishedScene && document.Revision() == m_publishedRevision;
    if (isPublished || now - m_publishedAt < kPublishInterval)
        return;

    auto live = model::PlanLiveScene(document.Get(), id);
    if (!live)
        return;

    m_publishedScene = id;
    m_publishedRevision = document.Revision();
    m_publishedAt = now;
    m_refusals = live->refusals;

    const auto events = m_feed.Publish(std::move(*live));
    const auto* current = m_feed.Current();
    auto site = std::make_shared<io::LiveSite>(
        io::LiveSite{current->scene.dump(), current->files, m_feed.MakeHello()});
    m_server->Publish(std::move(site), events);
}

void LivePreviewSession::ForgetDocument()
{
    m_publishedScene.clear();
}

void LivePreviewSession::StopListening()
{
    m_server->StopListening();
}

auto LivePreviewSession::Address() const -> std::string
{
    return "http://127.0.0.1:" + std::to_string(m_server->Port()) + model::kLiveFolder;
}

auto LivePreviewSession::NetworkAddress() const -> std::string
{
    const auto address = FindNetworkAddress();
    if (address.empty())
        return "";

    return "http://" + address + ":" + std::to_string(m_server->Port()) + model::kLiveFolder;
}

auto LivePreviewSession::Refusals() const -> const std::vector<std::string>&
{
    return m_refusals;
}

auto LivePreviewSession::ServesItsScene() const -> bool
{
    const auto path = std::string(model::kLiveFolder) + "scene.json";
    const auto response = io::FetchFromLocalServer(m_server->Port(), path);
    const auto bodyAt = response.find("\r\n\r\n");
    if (bodyAt == std::string::npos)
        return false;

    const auto scene = nlohmann::json::parse(response.substr(bodyAt), nullptr, false);
    return scene.is_object() && scene.contains("graph") && !scene["graph"]["nodes"].empty();
}

} // namespace gv::app

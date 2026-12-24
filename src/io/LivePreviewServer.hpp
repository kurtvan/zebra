#pragma once

// The live web preview's HTTP server: serves the scene the app publishes (model/LivePreview.hpp)
// on 127.0.0.1, or on the local network if asked, from threads of its own so the frame loop never
// waits for a browser, and pushes each change to every page listening over Server-Sent Events.
// Plain BSD sockets: no library.

#include "io/HttpRequest.hpp"
#include "io/LivePresetCache.hpp"
#include "model/LivePreview.hpp"

#include <atomic>
#include <condition_variable>
#include <cstdint>
#include <deque>
#include <filesystem>
#include <map>
#include <memory>
#include <mutex>
#include <optional>
#include <set>
#include <string>
#include <thread>
#include <vector>

namespace gv::io {

/// The port the live preview tries first, so a page that embeds it keeps working across runs.
inline constexpr int kLivePreviewPort = 7480;

/// What the server serves, replaced whole on each publish.
struct LiveSite {
    std::string sceneJson;
    std::map<std::string, std::filesystem::path> files; //!< LiveScene::files: the allow-list.
    std::string hello; //!< LiveFeed::MakeHello: the first event a page gets.
};

struct LiveServerOptions {
    int port{kLivePreviewPort}; //!< Tried first, then the next few. 0: any free port.
    bool onNetwork{false};      //!< Answer every device on the local network, not just this Mac.
    model::ConvertPreset convertPreset;
    std::filesystem::path playerScript; //!< zebra-player.js.
};

/// A request being answered.
struct LiveExchange {
    int client; //!< Its socket.
    HttpRequest request;
    std::string headers; //!< What every response to it starts with, after its status.
};

class LivePreviewServer
{
public:
    /// Listens as `options` say. Null, with `error` saying why, if no port could be had.
    static auto Start(LiveServerOptions options, std::string& error)
        -> std::unique_ptr<LivePreviewServer>;

    /// StopListening, then waits for the connections' threads: a preset being converted finishes
    /// first, so destroy it off the frame loop.
    ~LivePreviewServer();

    /// Lets go of the port and hangs up on every page. Quick: it waits for no browser.
    void StopListening();

    auto Port() const -> int;

    /// Serves `site` from now on and sends `events` (LiveFeed::Publish) to every page listening.
    void Publish(std::shared_ptr<const LiveSite> site, const std::vector<std::string>& events);

private:
    struct Connection {
        std::thread thread;
        std::shared_ptr<std::atomic<bool>> finished;
    };

    LivePreviewServer(LiveServerOptions options, int listener, int port);

    // The acceptor's thread.
    void AcceptConnections();
    void StartConnection(int client);
    void JoinFinishedConnections();

    // Each connection's thread: one request, then it hangs up.
    void ServeConnection(int client);
    /// The headers every response has, with those letting `request`'s page read it.
    auto MakeCommonHeaders(const HttpRequest& request) const -> std::string;
    void AnswerRequest(const LiveExchange& exchange);
    void
    SendTarget(const LiveExchange& exchange, const model::LiveTarget& target, const LiveSite& site);
    void SendPresetJson(const LiveExchange& exchange, const std::filesystem::path& milk);
    void SendEvents(const LiveExchange& exchange);
    /// Waits for the events after number `sent`, moving it on: a hello if there's no `sent` yet
    /// or some were dropped, a keep-alive if nothing happens, or empty once stopping.
    auto WaitForEventsAfter(std::optional<uint64_t>& sent) -> std::string;

    LiveServerOptions m_options;
    LivePresetCache m_presets;
    int m_listener;
    int m_port;
    int m_wakeAcceptor[2]{-1, -1}; //!< A pipe: closing its end [1] wakes the acceptor to stop.
    std::thread m_acceptor;
    std::vector<Connection>
        m_connections; //!< The acceptor's, then (once it ended) the destructor's.

    std::mutex m_mutex; //!< Guards everything below.
    std::condition_variable m_eventsAdded;
    bool m_stopping{false};
    std::shared_ptr<const LiveSite> m_site;
    std::deque<std::string> m_events; //!< The latest few, the last numbered m_eventCount.
    uint64_t m_eventCount{0};
    std::set<int> m_openSockets; //!< Shut down on stopping, to wake threads blocked on them.
};

/// GET http://127.0.0.1:<port><path>, with `headers` ("Range: bytes=0-1\r\n") added: the response,
/// headers and body, or empty if nothing answered. Reads until the server hangs up, or until the
/// response holds `stopAt` (for the event stream, which never ends). Blocks; for smoke runs and
/// tests.
auto FetchFromLocalServer(int port,
                          const std::string& path,
                          const std::string& headers = {},
                          const std::string& stopAt = {}) -> std::string;

} // namespace gv::io

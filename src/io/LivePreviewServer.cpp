// The live web preview's HTTP server: one thread accepts connections, and each connection gets a
// thread that answers one request. See LivePreviewServer.hpp.

#include "io/LivePreviewServer.hpp"

#include "common/log.hpp"

#include <arpa/inet.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <algorithm>
#include <array>
#include <cctype>
#include <cerrno>
#include <chrono>
#include <cstring>
#include <fstream>
#include <map>
#include <string_view>

namespace gv::io {

namespace {

constexpr int kPortsToTry = 10;
constexpr size_t kEventsKept = 32; //!< A page further behind reloads the scene (hello) instead.
constexpr size_t kLongestRequest = 16384;
constexpr auto kAcceptRetry = std::chrono::milliseconds(50);
constexpr int kRequestTimeoutSeconds = 5; //!< For a browser that connects and never asks.
/// How long an event stream stays silent: writing is how a page that has gone is noticed.
constexpr auto kKeepAlive = std::chrono::seconds(15);

// --- Sockets ---

/// `port` on this Mac's own address (`host` INADDR_LOOPBACK) or on all of them (INADDR_ANY).
auto MakeAddress(int port, in_addr_t host) -> sockaddr_in
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(host);
    return address;
}

/// A socket listening on `port` (0: any free one), or -1.
auto ListenOnPort(int port, bool onNetwork) -> int
{
    const int listener = socket(AF_INET, SOCK_STREAM, 0);
    if (listener < 0)
        return -1;

    // Else the port stays taken for a minute after Zebra quits with a page open.
    const int on = 1;
    setsockopt(listener, SOL_SOCKET, SO_REUSEADDR, &on, sizeof on);

    const auto address = MakeAddress(port, onNetwork ? INADDR_ANY : INADDR_LOOPBACK);
    const bool isListening =
        bind(listener, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0 &&
        listen(listener, SOMAXCONN) == 0;
    if (!isListening)
    {
        close(listener);
        return -1;
    }

    // A browser that hangs up before it's accepted must not leave accept() waiting for the next.
    fcntl(listener, F_SETFL, O_NONBLOCK);
    return listener;
}

/// A socket listening on `firstPort` or one of the few after it (0: any free port), or -1.
auto ListenNear(int firstPort, bool onNetwork) -> int
{
    for (int port = firstPort; port < firstPort + kPortsToTry; ++port)
    {
        const int listener = ListenOnPort(port, onNetwork);
        if (listener >= 0)
            return listener;
    }
    return -1;
}

auto PortOf(int listener) -> int
{
    sockaddr_in address{};
    socklen_t size = sizeof address;
    getsockname(listener, reinterpret_cast<sockaddr*>(&address), &size);
    return ntohs(address.sin_port);
}

void SetReadTimeout(int client)
{
    const timeval timeout{kRequestTimeoutSeconds, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
}

/// False once the other end has hung up.
auto SendAll(int client, std::string_view data) -> bool
{
    while (!data.empty())
    {
        const auto sent = send(client, data.data(), data.size(), 0);
        if (sent <= 0)
            return false;

        data.remove_prefix(static_cast<size_t>(sent));
    }
    return true;
}

/// Reads up to the blank line that ends a request's head. Empty if none came.
auto ReadRequestHead(int client) -> std::string
{
    std::string head;
    std::array<char, 2048> chunk;
    while (head.find("\r\n\r\n") == std::string::npos)
    {
        const auto count = recv(client, chunk.data(), chunk.size(), 0);
        if (count <= 0 || head.size() > kLongestRequest)
            return "";

        head.append(chunk.data(), static_cast<size_t>(count));
    }
    return head;
}

// --- Responses ---

/// `text` as a whole response.
void SendText(const LiveExchange& exchange, const std::string& type, const std::string& text)
{
    SendAll(exchange.client, "HTTP/1.1 200 OK\r\n" + exchange.headers + "Content-Type: " + type +
                                 "; charset=utf-8\r\nContent-Length: " +
                                 std::to_string(text.size()) + "\r\n\r\n" + text);
}

/// `status` is "404 Not Found"; it's the body too.
void SendError(const LiveExchange& exchange, const std::string& status)
{
    SendAll(exchange.client, "HTTP/1.1 " + status + "\r\n" + exchange.headers +
                                 "Content-Type: text/plain\r\nContent-Length: " +
                                 std::to_string(status.size()) + "\r\n\r\n" + status);
}

/// "HTTP/1.1 206 ..." and the headers saying which `part` of a file of `size` bytes follows.
auto DescribePart(const FilePart& part, uint64_t size) -> std::string
{
    const auto length =
        "Accept-Ranges: bytes\r\nContent-Length: " + std::to_string(part.length) + "\r\n";
    if (part.isWhole)
        return "HTTP/1.1 200 OK\r\n" + length;

    const auto last = part.first + part.length - 1;
    return "HTTP/1.1 206 Partial Content\r\n" + length + "Content-Range: bytes " +
           std::to_string(part.first) + "-" + std::to_string(last) + "/" + std::to_string(size) +
           "\r\n";
}

/// The Content-Type of `file`, by its extension.
auto ContentTypeOf(const std::filesystem::path& file) -> std::string
{
    static const std::map<std::string, std::string> kTypes = {
        {".mp4", "video/mp4"}, {".m4v", "video/mp4"},   {".mov", "video/quicktime"},
        {".png", "image/png"}, {".jpg", "image/jpeg"},  {".jpeg", "image/jpeg"},
        {".gif", "image/gif"}, {".webp", "image/webp"}, {".heic", "image/heic"},
        {".fs", "text/plain"}, {".milk", "text/plain"}, {".js", "text/javascript"},
    };
    std::string extension = file.extension().string(); // ".MOV", from a phone.
    for (char& c : extension)
        c = static_cast<char>(std::tolower(static_cast<unsigned char>(c)));

    const auto found = kTypes.find(extension);
    return found == kTypes.end() ? "application/octet-stream" : found->second;
}

/// Sends `part` of `stream` a piece at a time: a video may be larger than memory.
void SendFilePart(int client, std::ifstream& stream, const FilePart& part)
{
    std::vector<char> piece(256 * 1024);
    stream.seekg(static_cast<std::streamoff>(part.first));
    for (uint64_t left = part.length; left > 0;)
    {
        const auto wanted = std::min<uint64_t>(left, piece.size());
        stream.read(piece.data(), static_cast<std::streamsize>(wanted));
        const auto count = static_cast<size_t>(stream.gcount());
        if (count == 0 || !SendAll(client, {piece.data(), count}))
            return;

        left -= count;
    }
}

void SendFile(const LiveExchange& exchange, const std::filesystem::path& file)
{
    std::error_code error;
    const bool isFile = std::filesystem::is_regular_file(file, error);
    const auto size = isFile ? std::filesystem::file_size(file, error) : 0;
    std::ifstream stream(file, std::ios::binary);
    if (!isFile || error || !stream)
        return SendError(exchange, "404 Not Found");

    const auto part = ParseRange(exchange.request.Header("range"), size);
    if (!part)
        return SendError(exchange, "416 Range Not Satisfiable");

    const auto type = "Content-Type: " + ContentTypeOf(file) + "\r\n\r\n";
    if (SendAll(exchange.client, DescribePart(*part, size) + exchange.headers + type))
        SendFilePart(exchange.client, stream, *part);
}

} // namespace

// --- Starting and stopping ---

auto LivePreviewServer::Start(LiveServerOptions options, std::string& error)
    -> std::unique_ptr<LivePreviewServer>
{
    const int listener = ListenNear(options.port, options.onNetwork);
    if (listener < 0)
    {
        error = std::strerror(errno);
        return nullptr;
    }

    const int port = PortOf(listener);
    return std::unique_ptr<LivePreviewServer>(
        new LivePreviewServer(std::move(options), listener, port));
}

LivePreviewServer::LivePreviewServer(LiveServerOptions options, int listener, int port)
    : m_options(std::move(options))
    , m_presets(m_options.convertPreset)
    , m_listener(listener)
    , m_port(port)
{
    pipe(m_wakeAcceptor);
    m_acceptor = std::thread([this] { AcceptConnections(); });
}

LivePreviewServer::~LivePreviewServer()
{
    StopListening();
    for (auto& connection : m_connections)
        connection.thread.join();
}

void LivePreviewServer::StopListening()
{
    if (!m_acceptor.joinable())
        return;

    close(m_wakeAcceptor[1]);
    m_acceptor.join();
    close(m_wakeAcceptor[0]);
    close(m_listener);

    std::lock_guard lock(m_mutex);
    m_stopping = true;
    m_eventsAdded.notify_all();
    for (const int client : m_openSockets)
        shutdown(client, SHUT_RDWR);
}

auto LivePreviewServer::Port() const -> int
{
    return m_port;
}

void LivePreviewServer::Publish(std::shared_ptr<const LiveSite> site,
                                const std::vector<std::string>& events)
{
    std::lock_guard lock(m_mutex);
    m_site = std::move(site);
    for (const auto& event : events)
        m_events.push_back(event);
    m_eventCount += events.size();

    while (m_events.size() > kEventsKept)
        m_events.pop_front();
    m_eventsAdded.notify_all();
}

// --- The acceptor ---

void LivePreviewServer::AcceptConnections()
{
    // On macOS closing a socket doesn't wake a thread in accept(), so it waits for either the
    // listener or the pipe.
    std::array<pollfd, 2> waits{{{m_listener, POLLIN, 0}, {m_wakeAcceptor[0], POLLIN, 0}}};
    while (true)
    {
        poll(waits.data(), waits.size(), -1);
        if (waits[1].revents != 0)
            return;

        const int client = accept(m_listener, nullptr, nullptr);
        if (client >= 0)
            StartConnection(client);
        else
            std::this_thread::sleep_for(kAcceptRetry); // Out of file numbers, say: don't spin.
    }
}

void LivePreviewServer::StartConnection(int client)
{
    JoinFinishedConnections();
    fcntl(client, F_SETFL, 0); // It takes after the listener, which doesn't wait.

    // Writing to a page that has gone would otherwise end Zebra with SIGPIPE.
    const int on = 1;
    setsockopt(client, SOL_SOCKET, SO_NOSIGPIPE, &on, sizeof on);
    SetReadTimeout(client);
    {
        std::lock_guard lock(m_mutex);
        m_openSockets.insert(client);
    }

    auto finished = std::make_shared<std::atomic<bool>>(false);
    std::thread thread([this, client, finished] {
        ServeConnection(client);
        *finished = true;
    });
    m_connections.push_back({std::move(thread), finished});
}

void LivePreviewServer::JoinFinishedConnections()
{
    std::erase_if(m_connections, [](Connection& connection) {
        if (!*connection.finished)
            return false;

        connection.thread.join();
        return true;
    });
}

// --- Each connection ---

void LivePreviewServer::ServeConnection(int client)
{
    const auto request = ParseHttpRequest(ReadRequestHead(client));
    if (request)
        AnswerRequest({client, *request, MakeCommonHeaders(*request)});

    // Under the lock: once closed, the number may be another socket's.
    std::lock_guard lock(m_mutex);
    m_openSockets.erase(client);
    close(client);
}

auto LivePreviewServer::MakeCommonHeaders(const HttpRequest& request) const -> std::string
{
    // A file may change under the same name, so nothing is kept.
    std::string headers = "Connection: close\r\nCache-Control: no-cache\r\nVary: Origin\r\n";
    const auto origin = request.Header("origin");
    const bool mayRead = m_options.onNetwork ? !origin.empty() : IsSiteOnThisMac(origin);
    if (mayRead)
        headers += "Access-Control-Allow-Origin: " + origin + "\r\n";
    return headers;
}

void LivePreviewServer::AnswerRequest(const LiveExchange& exchange)
{
    // A website can point its own name at 127.0.0.1 to read what's served there as if it were
    // its own; the Host header still has that name.
    const bool isForThisMac = m_options.onNetwork || IsThisMac(exchange.request.Header("host"));
    if (!isForThisMac)
        return SendError(exchange, "403 Forbidden");

    if (exchange.request.method != "GET")
        return SendError(exchange, "405 Method Not Allowed");

    std::shared_ptr<const LiveSite> site;
    {
        std::lock_guard lock(m_mutex);
        site = m_site;
    }
    if (!site)
        return SendError(exchange, "404 Not Found");

    SendTarget(exchange, model::ResolveLivePath(site->files, exchange.request.path), *site);
}

void LivePreviewServer::SendTarget(const LiveExchange& exchange,
                                   const model::LiveTarget& target,
                                   const LiveSite& site)
{
    switch (target.kind)
    {
        case model::LiveTargetKind::Page:
            return SendText(exchange, "text/html", model::MakeLivePage());
        case model::LiveTargetKind::Scene:
            return SendText(exchange, "application/json", site.sceneJson);
        case model::LiveTargetKind::Player:
            return SendFile(exchange, m_options.playerScript);
        case model::LiveTargetKind::Media:
            return SendFile(exchange, target.file);
        case model::LiveTargetKind::PresetJson:
            return SendPresetJson(exchange, target.file);
        case model::LiveTargetKind::Events:
            return SendEvents(exchange);
        case model::LiveTargetKind::NotFound:
            return SendError(exchange, "404 Not Found");
    }
}

void LivePreviewServer::SendPresetJson(const LiveExchange& exchange,
                                       const std::filesystem::path& milk)
{
    const auto conversion = m_presets.Convert(milk);
    if (!conversion.failure.empty())
    {
        GV_LOG_WARN("live preview", "browsers can't play the preset %s: %s",
                    milk.filename().c_str(), conversion.failure.c_str());
        return SendError(exchange, "404 Not Found");
    }

    SendText(exchange, "application/json", conversion.json);
}

void LivePreviewServer::SendEvents(const LiveExchange& exchange)
{
    // "retry" has the browser reconnect a second after Zebra restarts, not its usual few.
    bool isListening = SendAll(exchange.client, "HTTP/1.1 200 OK\r\n" + exchange.headers +
                                                    "Content-Type: text/event-stream\r\n\r\n"
                                                    "retry: 1000\n\n");
    std::optional<uint64_t> sent;
    while (isListening)
    {
        const auto events = WaitForEventsAfter(sent);
        isListening = !events.empty() && SendAll(exchange.client, events);
    }
}

auto LivePreviewServer::WaitForEventsAfter(std::optional<uint64_t>& sent) -> std::string
{
    std::unique_lock lock(m_mutex);
    const auto hasNews = [&] { return m_stopping || !sent || *sent < m_eventCount; };
    if (!m_eventsAdded.wait_for(lock, kKeepAlive, hasNews))
        return ": still here\n\n";

    if (m_stopping)
        return "";

    const bool missedSome = !sent || m_eventCount - *sent > m_events.size();
    const uint64_t newCount = missedSome ? 0 : m_eventCount - *sent;
    sent = m_eventCount;
    if (missedSome)
        return m_site->hello;

    std::string events;
    for (size_t i = m_events.size() - newCount; i < m_events.size(); ++i)
        events += m_events[i];
    return events;
}

// --- Asking it ---

auto FetchFromLocalServer(int port,
                          const std::string& path,
                          const std::string& headers,
                          const std::string& stopAt) -> std::string
{
    const int server = socket(AF_INET, SOCK_STREAM, 0);
    SetReadTimeout(server);
    const auto address = MakeAddress(port, INADDR_LOOPBACK);
    std::string response;
    const std::string host =
        headers.find("Host:") == std::string::npos ? "Host: 127.0.0.1\r\n" : "";
    const bool asked =
        connect(server, reinterpret_cast<const sockaddr*>(&address), sizeof address) == 0 &&
        SendAll(server, "GET " + path + " HTTP/1.1\r\n" + host + headers + "\r\n");
    const auto isComplete = [&] {
        return !stopAt.empty() && response.find(stopAt) != std::string::npos;
    };

    std::array<char, 16384> chunk;
    ssize_t count = asked ? 1 : 0;
    while (count > 0 && !isComplete())
    {
        count = recv(server, chunk.data(), chunk.size(), 0);
        if (count > 0)
            response.append(chunk.data(), static_cast<size_t>(count));
    }
    close(server);
    return response;
}

} // namespace gv::io

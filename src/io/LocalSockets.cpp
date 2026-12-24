// Listening and connecting on this Mac with plain BSD sockets. See LocalSockets.hpp.

#include "io/LocalSockets.hpp"

#include <fcntl.h>
#include <netinet/in.h>
#include <poll.h>
#include <sys/socket.h>
#include <unistd.h>

#include <cerrno>
#include <cstdint>

namespace gv::io {

namespace {

constexpr int kPortsToTry = 10;
constexpr int kReadTimeoutSeconds = 5;
constexpr int kConnectTimeoutMs = 100; //!< This Mac answers at once, unless a program hangs.

/// `port` on this Mac's own address (`host` INADDR_LOOPBACK) or on all of them (INADDR_ANY).
auto MakeAddress(int port, in_addr_t host) -> sockaddr_in
{
    sockaddr_in address{};
    address.sin_family = AF_INET;
    address.sin_port = htons(static_cast<uint16_t>(port));
    address.sin_addr.s_addr = htonl(host);
    return address;
}

/// True once `connecting`, a socket that doesn't wait in connect(), has got through.
auto WaitUntilConnected(int connecting) -> bool
{
    pollfd wait{connecting, POLLOUT, 0};
    if (poll(&wait, 1, kConnectTimeoutMs) != 1)
        return false;

    int problem = 0;
    socklen_t size = sizeof problem;
    getsockopt(connecting, SOL_SOCKET, SO_ERROR, &problem, &size);
    return problem == 0;
}

/// macOS lets one program listen on a port of 127.0.0.1 and another on the same port of every
/// address, and a browser here reaches only the first: so a port that answers is taken.
auto IsAnswering(int port) -> bool
{
    const int probe = ConnectToThisMac(port);
    if (probe < 0)
        return false;

    close(probe);
    return true;
}

/// A socket listening on `port` (0: any free one), or -1.
auto ListenOnPort(int port, bool onNetwork) -> int
{
    if (port != 0 && IsAnswering(port))
    {
        errno = EADDRINUSE;
        return -1;
    }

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

} // namespace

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

auto ConnectToThisMac(int port) -> int
{
    const int connecting = socket(AF_INET, SOCK_STREAM, 0);
    if (connecting < 0)
        return -1;

    fcntl(connecting, F_SETFL, O_NONBLOCK);
    const auto address = MakeAddress(port, INADDR_LOOPBACK);
    const int result =
        connect(connecting, reinterpret_cast<const sockaddr*>(&address), sizeof address);
    const bool mayConnect = result == 0 || errno == EINPROGRESS;
    if (!mayConnect || !WaitUntilConnected(connecting))
    {
        close(connecting);
        return -1;
    }

    fcntl(connecting, F_SETFL, 0);
    return connecting;
}

void SetReadTimeout(int client)
{
    const timeval timeout{kReadTimeoutSeconds, 0};
    setsockopt(client, SOL_SOCKET, SO_RCVTIMEO, &timeout, sizeof timeout);
}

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

} // namespace gv::io

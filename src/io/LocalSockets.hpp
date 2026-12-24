#pragma once

// The few BSD socket calls the live web preview's server (LivePreviewServer.cpp) makes on this
// Mac: listening on a port nobody else answers on, connecting to one, and sending all of a text.

#include <string_view>

namespace gv::io {

/// A socket listening on `firstPort` or one of the few after it (0: any free port), for this Mac
/// only or, `onNetwork`, for every device. It doesn't wait in accept(). -1, with errno, if none
/// is free.
auto ListenNear(int firstPort, bool onNetwork) -> int;

/// The port `listener` got.
auto PortOf(int listener) -> int;

/// A socket connected to `port` on this Mac, or -1 if nothing answers there at once.
auto ConnectToThisMac(int port) -> int;

/// Stops waiting for `client` to say something after a few seconds: a browser may connect and
/// never ask.
void SetReadTimeout(int client);

/// False once the other end has hung up.
auto SendAll(int client, std::string_view data) -> bool;

} // namespace gv::io

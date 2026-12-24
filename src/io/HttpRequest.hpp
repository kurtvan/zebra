#pragma once

// The little HTTP the live web preview's server (LivePreviewServer.hpp) needs, without sockets:
// reading a request's head, which part of a file it asks for and who may ask.

#include <cstdint>
#include <map>
#include <optional>
#include <string>

namespace gv::io {

struct HttpRequest {
    std::string method; //!< "GET".
    std::string path;   //!< As sent, still %-escaped: "/live/media/presets/a%20b.json".
    std::map<std::string, std::string> headers; //!< By lower-case name.

    /// The header `name` (lower case), or empty.
    auto Header(const std::string& name) const -> std::string;
};

/// Reads a request's `head`: everything up to its blank line. Nullopt if it isn't HTTP.
auto ParseHttpRequest(const std::string& head) -> std::optional<HttpRequest>;

/// The part of a file a response sends.
struct FilePart {
    uint64_t first{0};
    uint64_t length{0};
    bool isWhole{true};
};

/// The part `range` (a Range header, or empty) asks for of a file of `size` bytes. The whole file
/// for a header this doesn't read (several ranges, say), as HTTP allows; nullopt if the part starts
/// past the file's end. Safari plays no video from a server without ranges.
auto ParseRange(const std::string& range, uint64_t size) -> std::optional<FilePart>;

/// True if `host`, a Host header, names this Mac itself ("localhost:3000", "127.0.0.1").
auto IsThisMac(const std::string& host) -> bool;

/// True if `origin`, an Origin header, is a site served from this Mac ("http://localhost:3000").
auto IsSiteOnThisMac(const std::string& origin) -> bool;

} // namespace gv::io

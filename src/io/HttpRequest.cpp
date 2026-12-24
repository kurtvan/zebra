// Reading HTTP requests for the live web preview. See HttpRequest.hpp.

#include "io/HttpRequest.hpp"

#include <algorithm>
#include <cctype>
#include <charconv>
#include <sstream>

namespace gv::io {

namespace {

auto LowerCase(std::string text) -> std::string
{
    std::transform(text.begin(), text.end(), text.begin(),
                   [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return text;
}

auto TrimSpaces(const std::string& text) -> std::string
{
    const auto first = text.find_first_not_of(" \t\r");
    if (first == std::string::npos)
        return "";

    return text.substr(first, text.find_last_not_of(" \t\r") - first + 1);
}

/// All of `text` as a number, or nullopt.
auto ParseNumber(const std::string& text) -> std::optional<uint64_t>
{
    uint64_t number = 0;
    const char* end = text.data() + text.size();
    const auto [stopped, error] = std::from_chars(text.data(), end, number);
    const bool isNumber = error == std::errc() && stopped == end;
    return isNumber ? std::optional(number) : std::nullopt;
}

} // namespace

auto HttpRequest::Header(const std::string& name) const -> std::string
{
    const auto found = headers.find(name);
    return found == headers.end() ? "" : found->second;
}

auto ParseHttpRequest(const std::string& head) -> std::optional<HttpRequest>
{
    std::istringstream lines(head);
    HttpRequest request;
    std::string version;
    lines >> request.method >> request.path >> version;
    if (!version.starts_with("HTTP/"))
        return std::nullopt;

    std::string line;
    std::getline(lines, line); // The end of the first line.
    while (std::getline(lines, line))
    {
        const auto colon = line.find(':');
        if (colon != std::string::npos)
            request.headers[LowerCase(line.substr(0, colon))] = TrimSpaces(line.substr(colon + 1));
    }
    return request;
}

auto ParseRange(const std::string& range, uint64_t size) -> std::optional<FilePart>
{
    const FilePart whole{0, size, true};
    const std::string unit = "bytes=";
    const auto dash = range.find('-');
    if (!range.starts_with(unit) || dash == std::string::npos)
        return whole;

    const auto first = ParseNumber(range.substr(unit.size(), dash - unit.size()));
    const auto last = ParseNumber(range.substr(dash + 1));
    const bool isLastBytes = dash == unit.size() && last.has_value(); // "bytes=-500"
    if (isLastBytes)
    {
        const uint64_t length = std::min(*last, size);
        if (length == 0)
            return std::nullopt;

        return FilePart{size - length, length, false};
    }

    const bool isOpenEnded = dash + 1 == range.size(); // "bytes=500-"
    const bool isReadable = first && (last || isOpenEnded);
    if (!isReadable || (last && *last < *first))
        return whole;

    if (*first >= size)
        return std::nullopt;

    const uint64_t end = last ? std::min(*last, size - 1) : size - 1;
    return FilePart{*first, end - *first + 1, false};
}

auto IsThisMac(const std::string& host) -> bool
{
    const bool isIpv6 = host.starts_with("[");
    const auto nameEnd = isIpv6 ? host.find(']') + 1 : host.find(':');
    const std::string name = LowerCase(host.substr(0, nameEnd));
    return name == "localhost" || name == "127.0.0.1" || name == "[::1]" ||
           name.ends_with(".localhost");
}

auto IsSiteOnThisMac(const std::string& origin) -> bool
{
    for (const std::string scheme : {"http://", "https://"})
        if (origin.starts_with(scheme))
            return IsThisMac(origin.substr(scheme.size()));
    return false;
}

} // namespace gv::io

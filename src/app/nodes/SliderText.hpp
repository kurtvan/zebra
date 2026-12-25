#pragma once

// The words on a node's slider rows that aren't the slider's own: what a wired setting is right
// now. Pure; NodeUi.cpp draws them.

#include <cstdio>
#include <optional>
#include <string>
#include <string_view>

namespace gv::app {

/// A slider format without the setting's name: "release %.2f s" gives "%.2f s".
inline auto NumberFormat(std::string_view format) -> std::string
{
    const size_t start = format.find('%');

    if (start == std::string_view::npos)
        return std::string(format);

    return std::string(format.substr(start));
}

/// What a wired setting is now, under the value set on its slider: "now 0.73 s", or "no signal"
/// while its wire carries nothing. `format` is the slider's.
inline auto DescribeLiveValue(const char* format, std::optional<double> live) -> std::string
{
    if (!live)
        return "no signal";

    char number[64];
    std::snprintf(number, sizeof(number), NumberFormat(format).c_str(), *live);

    return std::string("now ") + number;
}

} // namespace gv::app

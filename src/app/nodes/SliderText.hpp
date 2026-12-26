#pragma once

// The words and numbers around sliders: what a wired setting is right now, and what a slider's
// text box shows and accepts. Pure; NodeUi.cpp and ValueSlider.cpp draw them.

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <optional>
#include <string>
#include <string_view>
#include <utility>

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

/// What a slider's text box starts with: `value` in full (the setting is a float), not rounded
/// as the slider shows it, and with no exponent or trailing zeros.
inline auto WriteTypedNumber(double value, bool integer) -> std::string
{
    char text[64];

    for (int decimals = 0; decimals <= 9; ++decimals)
    {
        std::snprintf(text, sizeof(text), "%.*f", decimals, value);
        const auto read = static_cast<float>(std::strtod(text, nullptr));

        if (integer || read == static_cast<float>(value))
            break;
    }

    return text;
}

/// `text` without its spaces at either end, in lower case.
inline auto TrimAndLower(std::string_view text) -> std::string
{
    std::string trimmed(text);

    for (char& c : trimmed)
    {
        if (c >= 'A' && c <= 'Z')
            c = static_cast<char>(c - 'A' + 'a');
    }

    const size_t first = trimmed.find_first_not_of(' ');

    if (first == std::string::npos)
        return {};

    return trimmed.substr(first, trimmed.find_last_not_of(' ') - first + 1);
}

/// The words a slider format puts before and after its number: "low %.0f Hz" gives "low", "hz".
inline auto WordsAround(std::string_view format) -> std::pair<std::string, std::string>
{
    std::string plain(format);

    for (size_t at = plain.find("%%"); at != std::string::npos; at = plain.find("%%", at + 1))
        plain.replace(at, 2, "\x01");

    const size_t start = plain.find('%');

    if (start == std::string::npos)
        return {};

    const size_t end = plain.find_first_of("dfgeiu", start);
    std::string before = plain.substr(0, start);
    std::string after = end == std::string::npos ? std::string() : plain.substr(end + 1);
    std::ranges::replace(before, '\x01', '%');
    std::ranges::replace(after, '\x01', '%');

    return {TrimAndLower(before), TrimAndLower(after)};
}

/// The number typed into a slider's box: a plain one, with or without the words `format` shows
/// around it. Nullopt for anything else.
inline auto ReadTypedNumber(std::string_view text, std::string_view format) -> std::optional<double>
{
    const auto [before, after] = WordsAround(format);
    std::string number = TrimAndLower(text);

    if (!before.empty() && number.starts_with(before))
        number = TrimAndLower(std::string_view(number).substr(before.size()));

    if (!after.empty() && number.ends_with(after))
        number = TrimAndLower(std::string_view(number).substr(0, number.size() - after.size()));

    std::ranges::replace(number, ',', '.');

    // strtod also reads "inf", "nan" and hexadecimal, which nobody means here.
    if (number.empty() || number.find_first_not_of("0123456789.+-e") != std::string::npos)
        return std::nullopt;

    char* end = nullptr;
    const double value = std::strtod(number.c_str(), &end);
    const bool readAll = end == number.c_str() + number.size();

    if (!readAll || !std::isfinite(value))
        return std::nullopt;

    return value;
}

/// A typed number held to the slider's range, and rounded where the setting is a whole number.
inline auto FitToSlider(double value, double min, double max, bool integer) -> double
{
    const double whole = integer ? std::round(value) : value;

    return std::clamp(whole, std::min(min, max), std::max(min, max));
}

} // namespace gv::app

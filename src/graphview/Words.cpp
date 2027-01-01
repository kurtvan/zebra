// Cutting words short and breaking them into lines. See Words.hpp.

#include "graphview/Words.hpp"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <utility>

namespace gv::graphview {

namespace {

constexpr std::string_view kCut = "...";

/// What the app writes that the font lacks, and what stands in for it.
constexpr std::array<std::pair<std::string_view, std::string_view>, 12> kStandIns{{
    {"°", " deg"},
    {"×", "x"},
    {"·", "-"},
    {"–", "-"},
    {"—", "-"},
    {"−", "-"},
    {"…", "..."},
    {"→", "->"},
    {"▶", ">"},
    {"’", "'"},
    {"“", "\""},
    {"”", "\""},
}};

/// How many of the bytes from `start` are one letter of UTF-8.
auto LengthOfLetter(std::string_view text, std::size_t start) -> std::size_t
{
    constexpr unsigned kFollowerBits = 0xC0u;
    constexpr unsigned kFollower = 0x80u;
    std::size_t end = start + 1;
    while (end < text.size() &&
           (static_cast<unsigned char>(text[end]) & kFollowerBits) == kFollower)
        ++end;
    return end - start;
}

auto StandInFor(std::string_view letter) -> std::string_view
{
    const auto known =
        std::ranges::find(kStandIns, letter, [](const auto& pair) { return pair.first; });
    return known != kStandIns.end() ? known->second : "?";
}

/// How many letters fit in `width`: one at least.
auto LettersIn(float width, float size) -> std::size_t
{
    constexpr float kRounding = 0.001f;
    return static_cast<std::size_t>(
        std::max(std::floor(width / (size * kLetterWidth) + kRounding), 1.0f));
}

/// Takes the next line off `left`: up to a line break or `most` letters, whole words if it can.
auto TakeLine(std::string_view& left, std::size_t most) -> std::string
{
    std::size_t end = std::min(left.find('\n'), left.size());
    if (end > most)
    {
        const std::size_t space = left.rfind(' ', most);
        const bool hasWholeWord = space != std::string_view::npos && space > 0;
        end = hasWholeWord ? space : most;
    }

    std::string line{left.substr(0, end)};
    const bool endsAtGap = end < left.size() && (left[end] == ' ' || left[end] == '\n');
    left.remove_prefix(endsAtGap ? end + 1 : end);
    return line;
}

} // namespace

auto PlainLetters(std::string_view text) -> std::string
{
    std::string plain;
    plain.reserve(text.size());
    for (std::size_t at = 0; at < text.size();)
    {
        const std::size_t length = LengthOfLetter(text, at);
        const bool isPlain = static_cast<unsigned char>(text[at]) < 0x80u;
        plain += isPlain ? text.substr(at, 1) : StandInFor(text.substr(at, length));
        at += length;
    }
    return plain;
}

auto CutToFit(std::string_view text, float size, float width) -> std::string
{
    const std::size_t most = LettersIn(width, size);
    if (text.size() <= most)
        return std::string(text);
    if (most <= kCut.size())
        return std::string(text.substr(0, most));

    return std::string(text.substr(0, most - kCut.size())) + std::string(kCut);
}

auto BreakIntoLines(std::string_view text, float size, float width, int most)
    -> std::vector<std::string>
{
    const std::size_t letters = LettersIn(width, size);
    std::vector<std::string> lines;
    while (!text.empty() && std::ssize(lines) + 1 < most)
        lines.push_back(TakeLine(text, letters));

    if (!text.empty()) // the last line there's room for, with all that's left
    {
        std::string rest(text);
        std::ranges::replace(rest, '\n', ' ');
        lines.push_back(CutToFit(rest, size, width));
    }
    return lines;
}

auto NumberText(float number, int decimals) -> std::string
{
    std::array<char, 48> text{};
    std::snprintf(text.data(), text.size(), "%.*f", decimals, static_cast<double>(number));
    return text.data();
}

} // namespace gv::graphview

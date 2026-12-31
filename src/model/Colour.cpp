// Colour sums for the colour picker. See Colour.hpp.

#include "model/Colour.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>

namespace gv::model {

namespace {

/// Too small a difference to be another colour: a float's rounding.
constexpr double kSameChannel = 1e-6;

auto IsSame(float a, float b) -> bool
{
    return std::abs(static_cast<double>(a) - static_cast<double>(b)) <= kSameChannel;
}

auto IsSame(const Rgb& a, const Rgb& b, const Channels& compared) -> bool
{
    return (!compared[0] || IsSame(a.red, b.red)) && (!compared[1] || IsSame(a.green, b.green)) &&
           (!compared[2] || IsSame(a.blue, b.blue));
}

/// The value of one hexadecimal digit, or -1.
auto HexDigit(char digit) -> int
{
    if (digit >= '0' && digit <= '9')
        return digit - '0';
    if (digit >= 'a' && digit <= 'f')
        return digit - 'a' + 10;
    if (digit >= 'A' && digit <= 'F')
        return digit - 'A' + 10;
    return -1;
}

auto WithoutSpacesRound(std::string_view text) -> std::string_view
{
    const size_t start = text.find_first_not_of(" \t\r\n");
    if (start == std::string_view::npos)
        return {};

    const size_t end = text.find_last_not_of(" \t\r\n");
    return text.substr(start, end - start + 1);
}

} // namespace

auto ToRgb(const PickedColour& colour) -> Rgb
{
    /// How much of the hue there is in the channel whose own hue is `middle` sixths round.
    const auto channel = [&](double middle) {
        const double sixths = colour.hue * 6.0 - middle;
        const double away = std::abs(sixths - 6.0 * std::round(sixths / 6.0));
        const double share = std::clamp(2.0 - away, 0.0, 1.0);
        return static_cast<float>(colour.light * (1.0 - colour.strength * (1.0 - share)));
    };
    return {channel(0.0), channel(2.0), channel(4.0)};
}

auto ToPicked(const Rgb& colour) -> PickedColour
{
    const double red = colour.red, green = colour.green, blue = colour.blue;
    const double most = std::max({red, green, blue});
    const double least = std::min({red, green, blue});
    const double range = most - least;

    if (most <= 0.0 || range <= 0.0)
        return {0.0, 0.0, most};

    double sixths = 0.0;
    if (most == red)
        sixths = (green - blue) / range;
    else if (most == green)
        sixths = 2.0 + (blue - red) / range;
    else
        sixths = 4.0 + (red - green) / range;

    const double hue = sixths < 0.0 ? sixths / 6.0 + 1.0 : sixths / 6.0;
    return {hue, range / most, most};
}

auto FollowColour(const PickedColour& held, const Rgb& now, const Channels& compared)
    -> PickedColour
{
    const bool canTell = compared != Channels{};
    if (canTell && IsSame(ToRgb(held), now, compared))
        return held;

    PickedColour next = ToPicked(now);
    const bool isBlack = next.light <= 0.0;
    const bool isGrey = next.strength <= 0.0;

    if (isGrey)
        next.hue = held.hue;
    if (isBlack)
        next.strength = held.strength;

    return next;
}

auto ToHex(const Rgb& colour) -> std::string
{
    const auto step = [](float channel) {
        return static_cast<unsigned>(std::lround(std::clamp(channel, 0.f, 1.f) * 255.f));
    };
    char text[8];
    std::snprintf(text, sizeof(text), "#%02X%02X%02X", step(colour.red), step(colour.green),
                  step(colour.blue));
    return text;
}

auto ParseHex(std::string_view text) -> std::optional<Rgb>
{
    text = WithoutSpacesRound(text);
    if (text.starts_with('#'))
        text.remove_prefix(1);

    const bool isShort = text.size() == 3;
    const bool isWhole = text.size() == 6;
    if (!isShort && !isWhole)
        return std::nullopt;

    std::array<float, 3> channels{};
    const size_t digits = text.size() / channels.size();

    for (size_t i = 0; i < channels.size(); ++i)
    {
        const int high = HexDigit(text[i * digits]);
        const int low = HexDigit(text[i * digits + digits - 1]); // "F80" is "FF8800"
        if (high < 0 || low < 0)
            return std::nullopt;

        channels[i] = static_cast<float>(high * 16 + low) / 255.f;
    }
    return Rgb{channels[0], channels[1], channels[2]};
}

} // namespace gv::model

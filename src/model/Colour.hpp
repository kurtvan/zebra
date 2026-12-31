// Colours as numbers: red, green and blue, as settings keep them, and hue, strength and light, as a
// person picks them. The colour picker (app/nodes/ColourPicker) and model/nodes/NodeColours use it.
#pragma once

#include <array>
#include <optional>
#include <string>
#include <string_view>

namespace gv::model {

/// 0..1 each, as a node's settings are.
struct Rgb {
    float red{0.f};
    float green{0.f};
    float blue{0.f};

    auto operator==(const Rgb&) const -> bool = default;
};

/// 0..1 each. Doubles, so going there and back gives the settings' own floats again.
struct PickedColour {
    double hue{0.0}; //!< Round the wheel: 0 is red, a third green, two thirds blue, 1 red again.
    double strength{0.0}; //!< 0 is grey, 1 the hue at its fullest.
    double light{0.0};    //!< 0 is black, 1 as light as the hue gets.

    auto operator==(const PickedColour&) const -> bool = default;
};

/// Which of red, green and blue count, or are meant.
using Channels = std::array<bool, 3>;
inline constexpr Channels kEveryChannel{true, true, true};

auto ToRgb(const PickedColour& colour) -> Rgb;
/// Grey has no hue and black no strength either: those are 0.
auto ToPicked(const Rgb& colour) -> PickedColour;

/// What a picker that had `held` shows for a setting that's `now`: `held` while that still makes
/// `now`, so nothing drifts. If it doesn't, `now`, with the hue and strength of `held` where `now`
/// has none of its own. Only `compared` channels tell whether it does: a wired one isn't the
/// picker's to set. With none to compare, it's `now`.
auto FollowColour(const PickedColour& held,
                  const Rgb& now,
                  const Channels& compared = kEveryChannel) -> PickedColour;

/// "#FF8000", each channel to the nearest of 256.
auto ToHex(const Rgb& colour) -> std::string;
/// From "#FF8000", "ff8000" or "#F80", with spaces round it or not. Nullopt: it's none of those.
auto ParseHex(std::string_view text) -> std::optional<Rgb>;

} // namespace gv::model

#pragma once

// What each little display shows, as figures: how high the number was, how tall the bars are,
// where the sun stands. All from what its node gave or how it's set, so a display says what the
// node is doing. Displays.cpp draws them. Pure.

#include "graphview/Graph.hpp"

#include <array>
#include <optional>
#include <span>

namespace gv::graphview {

/// The node whose screen a node shows: its own, or for a group, the one inside that it names.
struct ScreenShown {
    Screen screen{Screen::None};
    int level{0}, node{0}; //!< Whose it is.
};

auto ScreenShownBy(const Graph& graph, int level, int node) -> ScreenShown;

/// How many samples a display is wide: about four seconds of them.
constexpr int kSamplesAcross = 240;

/// The samples of the node whose screen it is.
auto SamplesOf(const Graph& graph, const ScreenShown& shown) -> std::span<const float>;

/// The highest of the samples from `newest` up to `oldest` samples ago, or the one at `newest` if
/// that's none. 0 ago is the last one. Nullopt: nothing was recorded yet that long ago.
auto PeakAged(std::span<const float> samples, int newest, int oldest) -> std::optional<float>;

/// The sound's last two seconds, a bar for each stretch of them.
struct BandFigure {
    static constexpr int kBars = 8;
    static constexpr int kSamplesPerBar = 15;

    /// How high each was at its loudest, the oldest first. Nullopt: it's from before there was
    /// anything.
    std::array<std::optional<float>, kBars> bars{};
};

auto BandFigureOf(std::span<const float> samples) -> BandFigure;

/// Seen from behind a block, looking the way the camera looks.
struct LightFigure {
    float across{0.0f}; //!< The sun: -1 left to 1 right. 0 is straight ahead, both ends behind.
    float up{0.0f};     //!< 0 on the horizon, 1 overhead.

    // The end of the shadow, from the block: up to 1 long.
    float shadowAcross{0.0f}, shadowAway{0.0f};

    bool isInFront{true}; //!< The sun's ahead, so the side of the block that's seen is dark.

    auto ShadowLength() const -> float;
};

auto LightFigureOf(const Graph& graph, const ScreenShown& light) -> LightFigure;

} // namespace gv::graphview

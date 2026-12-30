#pragma once

// What each little display shows, as figures: where the sun stands, how tall the bars are. All
// from the settings as their wires have them now, so a display says what its node is doing.
// Displays.cpp draws them. Pure.

#include "graphview/Graph.hpp"

#include <array>

namespace gv::graphview {

/// The node whose screen a node shows: its own, or for a group, the one inside that it names.
struct ScreenShown {
    Screen screen{Screen::None};
    int level{0}, node{0}; //!< Whose it is.
};

auto ScreenShownBy(const Graph& graph, int level, int node) -> ScreenShown;

/// The LFO with a few seconds of it on either side.
struct LfoFigure {
    float waves{1.0f}; //!< How many there are across.
    float tall{0.0f};  //!< 0..1: more with a bigger amount on what it moves, never quite 0.
    double turns{0.0}; //!< Where it is now, in whole waves. That's the middle, where the ball is.

    /// -1..1 at a place across, 0..1.
    auto HeightAt(float across) const -> float;
};

auto LfoFigureOf(const Graph& graph, const ScreenShown& lfo) -> LfoFigure;

/// The band's loudness, split over a few bars.
struct BandFigure {
    static constexpr int kBars = 8;

    float level{0.0f};               //!< The frame's height, 0..1.
    std::array<float, kBars> bars{}; //!< Shares of the frame. The tallest is how loud it is.
};

auto BandFigureOf(const Graph& graph, const ScreenShown& band) -> BandFigure;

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

/// A ball that goes evenly from black on its left to white on its right, as Contrast leaves it.
struct ContrastFigure {
    float greyHalf{0.5f}; //!< Black up to here left of its middle, white from here right of it. 1:
                          //!< the ball's edges.
};

auto ContrastFigureOf(const Graph& graph, const ScreenShown& contrast) -> ContrastFigure;

/// A mountain made of octaves: each adds smaller, narrower bumps.
struct OctavesFigure {
    static constexpr int kMost = 7;

    float count{1.0f};

    /// 0..1 at a place across, 0..1.
    auto HeightAt(float across) const -> float;
    /// How much of octave `which` (from 0) is in, 0..1.
    auto ShareOfOctave(int which) const -> float;
};

auto OctavesFigureOf(const Graph& graph, const ScreenShown& octaves) -> OctavesFigure;

/// The sound coming in: -1..1 at a place across, 0..1.
auto SoundAt(double seconds, float across) -> float;

} // namespace gv::graphview

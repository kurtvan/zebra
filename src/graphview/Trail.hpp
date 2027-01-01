#pragma once

// What's over the graph to click on: the trail along the window's top, from the scene to the group
// being worked in, and the button that turns every node. Pure, so clicks and drawing agree on where
// they are.

#include "graphview/Face.hpp"
#include "graphview/Words.hpp"

#include <vector>

namespace gv::graphview {

inline constexpr float kHudMargin = 40.0f;
inline constexpr float kHudTextSize = 13.0f;

struct TrailStep {
    int level{0};
    Rect box{}; //!< In points, from the window's bottom left.
};

/// The way from the scene to `level`.
auto TrailTo(const Graph& graph, int level, float windowHeight) -> std::vector<TrailStep>;

/// The button that turns every node, in the bar along the window's bottom.
inline auto TurnButton(float windowWidth) -> Rect
{
    constexpr float kWide = 186.0f;
    const float right = windowWidth - kHudMargin;
    return {right - kWide, 9.0f, right, 39.0f};
}

} // namespace gv::graphview

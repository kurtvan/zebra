#pragma once

// The trail along the window's top, from the scene to the group being worked in. Pure, so clicks and
// drawing agree on where each step is.

#include "Graph.hpp"

#include <string_view>
#include <vector>

namespace gv::prototype {

inline constexpr float kHudMargin = 40.0f;
inline constexpr float kHudTextSize = 13.0f;
/// Fira Mono: every letter is this wide, in shares of its size.
inline constexpr float kLetterWidth = 0.6f;

inline auto WidthOf(std::string_view text, float size) -> float
{
    return static_cast<float>(text.size()) * size * kLetterWidth;
}

struct TrailStep {
    int level{0};
    Rect box{}; //!< In points, from the window's bottom left.
};

/// The way from the scene to `level`.
auto TrailTo(const Graph& graph, int level, float windowHeight) -> std::vector<TrailStep>;

} // namespace gv::prototype

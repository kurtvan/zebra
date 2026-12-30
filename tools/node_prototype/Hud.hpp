#pragma once

// The few flat things over the graph: the trail back up, how long a frame takes, and what the hands
// do.

#include "Graph.hpp"
#include "Lettering.hpp"

namespace gv::prototype {

struct HudState {
    const Graph& graph;
    int level{0};
    float width{0.0f}, height{0.0f}; //!< The window, in points.
    float line{1.0f};                //!< How thick its lines are, in points.
    float milliseconds{0.0f}; //!< What the graphics card took for the graph. Below 0: not known.
    float landscapeMilliseconds{0.0f}; //!< And for the picture behind it.
    bool leans{false};
    Side side{Side::Front}; //!< The one every node shows, or is turning to.
    int style{0};           //!< In kStyles.
};

void DrawHud(Lettering& lettering, const HudState& state);

} // namespace gv::prototype

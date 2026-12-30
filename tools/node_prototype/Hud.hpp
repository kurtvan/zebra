#pragma once

// The few flat things over the graph: the trail back up, how long a frame takes, and what the hands
// do.

#include "graphview/Graph.hpp"
#include "graphview/draw/Lettering.hpp"

namespace gv::prototype {

struct HudState {
    const graphview::Graph& graph;
    int level{0};
    float width{0.0f}, height{0.0f}; //!< The window, in points.
    float line{1.0f};                //!< How thick its lines are, in points.
    float milliseconds{0.0f}; //!< What the graphics card took for the graph. Below 0: not known.
    float landscapeMilliseconds{0.0f}; //!< And for the picture behind it.
    bool leans{false};
    graphview::Side side{graphview::Side::Front}; //!< The one every node shows, or is turning to.
};

void DrawHud(graphview::Lettering& lettering, const HudState& state);

} // namespace gv::prototype

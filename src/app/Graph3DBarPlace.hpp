#pragma once

// Where the 3D graph's bar goes: beside what's selected, and off the nodes round it if there's
// room. Graph3DControls draws it there. Pure.

#include "graphview/Fronts.hpp"

#include <vector>

namespace gv::app {

struct BarSurroundings {
    const graphview::Graph& graph;
    int level{0};
    const std::vector<graphview::Front>& fronts; //!< Every node of the level.
    graphview::Rect around{};                    //!< All that's selected.
    float paneWidth{0.f}, paneHeight{0.f};
};

/// For a bar this big, in points from the pane's bottom left. Under what's selected, or else over
/// it or at a side of it, wherever it covers no other node, or at least no title and no pins. If
/// there's no such place it's under or over it, in the pane and off the graph's own signs.
auto PlaceBar(const BarSurroundings& among, float wide, float tall) -> graphview::Rect;

} // namespace gv::app

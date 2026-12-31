#pragma once

// What lies behind the 3D graph in Zebra: the live picture, dimmed as behind the 2D graph, or the
// theme's own ground with nothing live. GraphEditor asks for it, draw/GraphPainter.hpp draws it.

#include "graphview/Backdrop.hpp"

#include <imgui.h>

namespace gv::app {

struct LivePicture {
    unsigned int texture{0}; //!< 0: nothing is live.
    int width{0}, height{0};
};

/// `live` as big as fits in `pane` (points), in its middle, darkened by `dim` (0..1).
auto MakeBackdrop(const LivePicture& live, ImVec2 pane, float dim) -> graphview::Backdrop;

} // namespace gv::app

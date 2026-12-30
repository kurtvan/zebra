#pragma once

// The little drawings on nodes' faces that show what their settings do. They're only to look at:
// the sliders are the controls. To add one: an entry in the table in Displays.cpp and its drawing.
// Pure.

#include "graphview/Figures.hpp"
#include "graphview/Sketch.hpp"

namespace gv::graphview {

/// Whether a screen is one of these drawings, and not a preview of the real thing.
auto IsDisplay(Screen screen) -> bool;

/// Puts what's on a display this big now in `marks`, and nothing else. Give it the same ones each
/// time, and it takes no new memory.
void DrawDisplay(const Graph& graph,
                 const ScreenShown& shown,
                 const Canvas& canvas,
                 std::vector<Mark>& marks);

} // namespace gv::graphview

#pragma once

// The little drawings that fill the blocks of nodes with no picture, showing what they're doing.
// They're only to look at: the sliders are the controls. To add one: a value in Screen, an entry in
// the table in Displays.cpp and its drawing. Pure.

#include "graphview/Figures.hpp"
#include "graphview/Sketch.hpp"

#include <string_view>

namespace gv::graphview {

/// Whether a screen is one of these drawings, and not a preview of the real thing.
auto IsDisplay(Screen screen) -> bool;

/// The display of this type of node (Block::type). None: it has none.
auto DisplayOfType(std::string_view type) -> Screen;

/// Puts what's on a display this big now in `marks`, and nothing else. Give it the same ones each
/// time, and it takes no new memory.
void DrawDisplay(const Graph& graph,
                 const ScreenShown& shown,
                 const Canvas& canvas,
                 std::vector<Mark>& marks);

} // namespace gv::graphview

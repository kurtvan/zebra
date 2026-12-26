#pragma once

// Help (Help.hpp) for things on the node canvas. The canvas measures in its own zoomed coordinates and the
// help box is drawn on the screen: these convert between them.

#include "app/Help.hpp"

namespace gv::app {

/// Explains the area from `min` to `max` in canvas coordinates. The caller checks it's hovered.
void ExplainCanvasArea(const HelpText& help, ImVec2 min, ImVec2 max);
/// Explains the last item, if the pointer is on it. Also works in a node's popup, which is on the screen.
void ExplainCanvasItem(const HelpText& help);

} // namespace gv::app

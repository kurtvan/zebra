#pragma once

// How big the 2D graph draws a node, for the 3D graph's Arrange: both graphs share one set of
// places, and there most nodes are wider than their blocks. The canvas isn't drawn meanwhile, so
// it's measured with the node's own controls (GraphEditorNodes.cpp has what's round them).

#include "app/nodes/NodeUi.hpp"
#include "model/Arrange.hpp"

namespace gv::app {

/// In the show's units. Dear ImGui measures it, so only inside a window. `hasPreviews`: the
/// Previews switch is on.
auto MeasureCanvasNode(const model::Node& node,
                       const model::Graph& level,
                       bool hasPreviews,
                       NodeContext& app) -> model::ArrangeSize;

} // namespace gv::app

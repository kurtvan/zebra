#pragma once

// A node's Number output over the last two seconds, scrolling left: the plot the Envelope and Beat
// nodes show under their settings.

#include "app/nodes/NodeUi.hpp"

namespace gv::app::nodes {

constexpr float kSignalPlotHeight = 34.f;

/// Draws `node`'s output (from context.Signals(), clamped to 0..1) as a scrolling line, with a dot
/// at its value now.
void DrawSignalPlot(const model::Node& node, NodeContext& context);

} // namespace gv::app::nodes

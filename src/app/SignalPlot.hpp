#pragma once

// Draws a Number or Audio node's preview with ImGui: a graph of its last few seconds, or a level
// meter. Part of the node previews (SignalPreviews plans them, GraphEditorPreviews.cpp places them).

#include "thumbnails/SignalHistory.hpp"

#include <imgui.h>

#include <vector>

namespace gv::app {

inline constexpr float kMeterHeight = 16.f;

/// The height of a graph or a meter for a node `width` wide.
auto SignalPlotHeight(thumbnails::SignalShape shape, float width) -> float;

/// Draws `samples` (oldest first) in the box `min` to `max`: a line in `colour` with the area under
/// it filled, and the current value marked at the right edge.
void DrawSignalGraph(ImDrawList* draw,
                     ImVec2 min,
                     ImVec2 max,
                     const std::vector<float>& samples,
                     const ImVec4& colour);

/// Draws a bar in the box `min` to `max` as long as `samples`' last value (a level), in `colour`.
void DrawSignalMeter(ImDrawList* draw,
                     ImVec2 min,
                     ImVec2 max,
                     const std::vector<float>& samples,
                     const ImVec4& colour);

/// Where a level of 0 to 1 (RMS) sits on a meter's length, 0 to 1: a quiet sound fills more of it
/// than its RMS says, as it sounds.
auto MeterFill(float level) -> float;

} // namespace gv::app

#pragma once

// The "x.x ms" badge over a node on the canvas: whether it shows, its number and colour, from
// what the node costs live (engine::NodeCost) and what its preview costs the editor. Pure;
// GraphEditorCosts.cpp draws it.

#include <optional>
#include <string>

namespace gv::app {

/// What a node costs a frame in the live picture (engine::NodeCost's numbers).
struct LiveNodeCost {
    double gpuMs{0.0};
    double cpuMs{0.0};
};

/// A node's badge: what it says and how loud.
struct NodeCostBadge {
    double ms{0.0};
    bool amber{false};   //!< Over kAmberMs: worth looking at.
    bool preview{false}; //!< The number is its preview's cost, not the live picture's.
};

/// Below this a node gets no badge.
constexpr double kBadgeFromMs = 1.0;
/// Above this the badge turns amber.
constexpr double kAmberMs = 4.0;

/// Below this canvas zoom a badge's number is too small to read.
constexpr float kBadgeReadableZoom = 0.5f;

/// Whether `badge` is drawn at `zoom`. Zoomed far out only the amber ones stay, as a warning.
inline auto ShowsBadgeAtZoom(const NodeCostBadge& badge, float zoom) -> bool
{
    return badge.amber || zoom >= kBadgeReadableZoom;
}

/// The badge for a node costing `liveMs` a frame in the live picture (nullopt: not measured) and
/// `previewMs` for each drawing of its preview (nullopt: none). The larger shows, if over
/// kBadgeFromMs.
inline auto BadgeForCosts(std::optional<double> liveMs, std::optional<double> previewMs)
    -> std::optional<NodeCostBadge>
{
    const double live = liveMs.value_or(0.0);
    const double preview = previewMs.value_or(0.0);
    const bool previewCostsMore = preview > live;
    const double ms = previewCostsMore ? preview : live;

    if (ms <= kBadgeFromMs)
        return std::nullopt;

    return NodeCostBadge{ms, ms > kAmberMs, previewCostsMore};
}

} // namespace gv::app

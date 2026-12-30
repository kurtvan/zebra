// Lays out the trail's boxes. See Trail.hpp.

#include "graphview/Trail.hpp"

#include <algorithm>

namespace gv::graphview {

auto TrailTo(const Graph& graph, int level, float windowHeight) -> std::vector<TrailStep>
{
    constexpr float kBoxHeight = 34.0f;
    constexpr float kPadding = 13.0f;
    constexpr float kBetween = 26.0f;

    std::vector<TrailStep> trail;
    for (int at = level; at >= 0; at = graph.levels[static_cast<std::size_t>(at)].parent)
        trail.push_back({.level = at});
    std::ranges::reverse(trail);

    float left = kHudMargin;
    for (TrailStep& step : trail)
    {
        const std::string& name = graph.levels[static_cast<std::size_t>(step.level)].name;
        const float width = WidthOf(name, kHudTextSize) + 2.0f * kPadding;
        const float top = windowHeight - kHudMargin;
        step.box = {left, top - kBoxHeight, left + width, top};
        left += width + kBetween;
    }
    return trail;
}

} // namespace gv::graphview

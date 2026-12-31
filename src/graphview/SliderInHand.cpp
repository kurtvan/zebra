// Taking sliders and finding them again. See SliderInHand.hpp.

#include "graphview/SliderInHand.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

auto NodeAt(const Graph& graph, const Picked& at) -> const Node&
{
    const Level& level = graph.levels[static_cast<std::size_t>(at.level)];
    return level.nodes[static_cast<std::size_t>(at.node)];
}

auto RowAt(const Graph& graph, const Picked& node, int row) -> const Row&
{
    return NodeAt(graph, node).rows[static_cast<std::size_t>(row)];
}

/// Where along its groove its knob is, 0..1.
auto KnobOf(const Graph& graph, const SliderInHand& slider) -> float
{
    const int place = RowAt(graph, slider.node, slider.place.row).setting;
    const Setting& setting = graph.settings[static_cast<std::size_t>(place)];
    if (slider.place.isAmount)
        return (setting.amount + 1.0f) * 0.5f;

    return ShareOf(setting, setting.value);
}

} // namespace

auto TakeSlider(const Graph& graph, const Picked& node, Vec3 onFace) -> std::optional<SliderInHand>
{
    constexpr float kKnobReach = 9.0f;
    const SliderPlace place = SliderUnder(NodeAt(graph, node), onFace);
    if (place.row < 0)
        return std::nullopt;

    SliderInHand slider{.node = node, .place = place, .row = RowAt(graph, node, place.row).id};
    const Rect groove = GrooveOf(graph, slider);
    const float off = onFace.x - Mix(groove.left, groove.right, KnobOf(graph, slider));
    if (std::abs(off) <= kKnobReach)
        slider.grabbed = off;
    return slider;
}

auto FindAgain(const Graph& was, const SliderInHand& slider, const Graph& now)
    -> std::optional<SliderInHand>
{
    const Picked node = FindAgain(was, slider.node, now);
    if (node.node < 0)
        return std::nullopt;

    const std::vector<Row>& rows = NodeAt(now, node).rows;
    const auto row = std::ranges::find(rows, slider.row, &Row::id);
    const bool isThere = row != rows.end() && CanSlide(*row) &&
                         (!slider.place.isAmount || row->hasAmount) &&
                         !NodeAt(now, node).isCollapsed;
    if (!isThere)
        return std::nullopt;

    SliderInHand same = slider;
    same.node = node;
    same.place.row = static_cast<int>(row - rows.begin());
    return same;
}

auto NameOf(const Graph& graph, const SliderInHand& slider) -> SliderName
{
    return {NameOf(graph, slider.node), slider.row, slider.place.isAmount};
}

auto GrooveOf(const Graph& graph, const SliderInHand& slider) -> Rect
{
    const Node& node = NodeAt(graph, slider.node);
    return slider.place.isAmount ? AmountGrooveOf(node, slider.place.row)
                                 : GrooveOf(node, slider.place.row);
}

auto ShareAt(const Graph& graph, const SliderInHand& slider, float x) -> float
{
    const Rect groove = GrooveOf(graph, slider);
    const float along = x - slider.grabbed - groove.left;
    return std::clamp(along / (groove.right - groove.left), 0.0f, 1.0f);
}

} // namespace gv::graphview

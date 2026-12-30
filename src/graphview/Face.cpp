// A node's layout. See Face.hpp.

#include "graphview/Face.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kMargin = 28.0f;
constexpr float kScreenHeight = 96.0f;
constexpr float kLeastAmount = -1.0f;
constexpr float kMostAmount = 1.0f;

/// How much height each thing takes. A group's rows are closer together: it can't grow, and has to
/// have room for every amount.
struct Heights {
    float title{60.0f}, name{33.0f}, slider{44.0f}, amount{24.0f};
};

auto HeightsOn(const Node& node) -> Heights
{
    return node.IsGroup() ? Heights{.title = 54.0f, .name = 30.0f, .slider = 36.0f, .amount = 24.0f}
                          : Heights{};
}

/// Room at the sides of what's on the face. A group has a line inside its edge to stay clear of.
auto MarginOf(const Node& node) -> float
{
    return node.IsGroup() ? kGroupRim + 14.0f : kMargin;
}

auto TopOf(const Node& node) -> float
{
    return node.half.y - (node.IsGroup() ? 12.0f : 0.0f);
}

auto RowHeight(const Row& row, const Heights& heights) -> float
{
    const float itself = row.setting >= 0 ? heights.slider : heights.name;
    return itself + (row.hasAmount ? heights.amount : 0.0f);
}

} // namespace

auto HeightOf(const Node& node) -> float
{
    if (node.IsGroup())
        return node.half.y * 2.0f;

    const Heights heights = HeightsOn(node);
    float height = heights.title + 16.0f;
    if (node.screen != Screen::None)
        height += kScreenHeight + 14.0f;
    for (const Row& row : node.rows)
        height += RowHeight(row, heights);
    return height;
}

auto TitleAt(const Node& node) -> Vec3
{
    return {-node.half.x + MarginOf(node), TopOf(node) - 42.0f, node.half.z};
}

auto ScreenOf(const Node& node) -> Rect
{
    const float right = node.half.x - MarginOf(node);
    if (node.IsGroup())
        return {node.half.x * 0.12f, -node.half.y + MarginOf(node), right,
                node.half.y - MarginOf(node)};

    const float top = TopOf(node) - HeightsOn(node).title;
    return {-right, top - kScreenHeight, right, top};
}

auto RowTop(const Node& node, int row) -> float
{
    const Heights heights = HeightsOn(node);
    float top = TopOf(node) - heights.title;
    if (node.screen != Screen::None && !node.IsGroup())
        top -= kScreenHeight + 14.0f;

    for (int i = 0; i < row; ++i)
        top -= RowHeight(node.rows[static_cast<std::size_t>(i)], heights);
    return top;
}

auto GrooveOf(const Node& node, int row) -> Rect
{
    const float height = RowTop(node, row) - 30.0f;
    const float left = -node.half.x + MarginOf(node) + 6.0f;
    const float right = node.IsGroup() ? 0.0f : node.half.x - kMargin - 6.0f;
    return {left, height, right, height};
}

auto AmountGrooveOf(const Node& node, int row) -> Rect
{
    constexpr float kRoomForName = 46.0f;
    constexpr float kRoomForNumber = 40.0f;
    const Rect above = GrooveOf(node, row);
    const float height = RowTop(node, row) - HeightsOn(node).slider - 10.0f;
    return {above.left + kRoomForName, height, above.right - kRoomForNumber, height};
}

auto InputPin(const Node& node, int row) -> Vec3
{
    return {-node.half.x - kPinHalf, RowTop(node, row) - 13.0f, 0.0f};
}

auto OutputPin(const Node& node, int row) -> Vec3
{
    const float height = row < 0 ? node.half.y - 38.0f : RowTop(node, row) - 13.0f;
    return {node.half.x + kPinHalf, height, 0.0f};
}

auto SliderUnder(const Node& node, Vec3 point) -> SliderPlace
{
    constexpr float kReach = 12.0f;
    float nearest = kReach;
    SliderPlace under;
    const auto tryOne = [&](const Rect& groove, SliderPlace slider) {
        const float off = std::abs(point.y - groove.top);
        const bool isAlong = point.x > groove.left - kReach && point.x < groove.right + kReach;
        if (!isAlong || off >= nearest)
            return;

        nearest = off;
        under = slider;
    };

    for (int row = 0; row < static_cast<int>(node.rows.size()); ++row)
    {
        const Row& shown = node.rows[static_cast<std::size_t>(row)];
        if (shown.setting < 0)
            continue;

        tryOne(GrooveOf(node, row), {row, false});
        if (shown.hasAmount)
            tryOne(AmountGrooveOf(node, row), {row, true});
    }
    return under;
}

void SlideTo(const Node& node, SliderPlace slider, Setting& setting, float x)
{
    const Rect groove =
        slider.isAmount ? AmountGrooveOf(node, slider.row) : GrooveOf(node, slider.row);
    const float share = std::clamp((x - groove.left) / (groove.right - groove.left), 0.0f, 1.0f);
    if (slider.isAmount)
        setting.amount = Mix(kLeastAmount, kMostAmount, share);
    else
        setting.value = Mix(setting.low, setting.high, share);
}

auto ShareOf(const Setting& setting, float value) -> float
{
    return (value - setting.low) / (setting.high - setting.low);
}

} // namespace gv::graphview

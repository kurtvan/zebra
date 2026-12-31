// Finds the bar's place. See Graph3DBarPlace.hpp.

#include "app/Graph3DBarPlace.hpp"

#include "graphview/Face.hpp"
#include "graphview/Wiring.hpp"

#include <algorithm>
#include <array>

namespace gv::app {

using graphview::Rect;

namespace {

/// The best first: under what's selected, over it, and at its right and left.
auto PlacesBeside(const BarSurroundings& among, float wide, float tall) -> std::array<Rect, 6>
{
    constexpr float kMargin = 8.f; // to the pane's edges
    constexpr float kBetween = 6.f;
    const Rect& around = among.around;
    const float farthestRight = std::max(among.paneWidth - kMargin - wide, kMargin);
    const float highest = std::max(among.paneHeight - kMargin - tall, kMargin);
    const auto at = [&](float left, float bottom) {
        const float x = std::clamp(left, kMargin, farthestRight);
        const float y = std::clamp(bottom, kMargin, highest);
        return Rect{x, y, x + wide, y + tall};
    };

    const float under = around.bottom - kBetween - tall;
    const float over = around.top + kBetween;
    const float besideTop = around.top - tall;
    return {at(around.left, under),
            at(around.left, over),
            at(around.right - wide, under),
            at(around.right - wide, over),
            at(around.right + kBetween, besideTop),
            at(around.left - kBetween - wide, besideTop)};
}

/// The nodes, each with the pins at its sides.
auto NodesIn(const BarSurroundings& among) -> std::vector<Rect>
{
    std::vector<Rect> boxes;
    for (const graphview::Front& front : among.fronts)
    {
        const float pins = 2.f * graphview::kPinHalf * front.scale;
        const Rect& box = front.box;
        boxes.push_back({box.left - pins, box.bottom, box.right + pins, box.top});
    }
    return boxes;
}

void AddTitleAndPins(std::vector<Rect>& boxes,
                     const graphview::Front& front,
                     const graphview::Level& level)
{
    const graphview::Node& node = level.nodes[static_cast<std::size_t>(front.node)];
    const auto inPane = [&](const Rect& onNode) {
        const float x = (front.box.left + front.box.right) * 0.5f;
        const float y = (front.box.bottom + front.box.top) * 0.5f;
        return Rect{x + onNode.left * front.scale, y + onNode.bottom * front.scale,
                    x + onNode.right * front.scale, y + onNode.top * front.scale};
    };

    const float underTitle = graphview::TitleAt(node).y;
    boxes.push_back(inPane({-node.half.x, underTitle, node.half.x, node.half.y}));
    for (const graphview::Pin& pin : graphview::PinsOf(level, front.node))
    {
        const graphview::Vec3 at =
            pin.isInput ? graphview::InputPin(node, pin.row) : graphview::OutputPin(node, pin.row);
        constexpr float kHalf = graphview::kPinHalf;
        boxes.push_back(inPane({at.x - kHalf, at.y - kHalf, at.x + kHalf, at.y + kHalf}));
    }
}

auto TitlesAndPinsIn(const BarSurroundings& among) -> std::vector<Rect>
{
    const graphview::Level& level = among.graph.levels[static_cast<std::size_t>(among.level)];
    std::vector<Rect> boxes;
    for (const graphview::Front& front : among.fronts)
    {
        if (front.isStraight)
            AddTitleAndPins(boxes, front, level);
        else
            boxes.push_back(front.box); // turned, they can be anywhere on it
    }
    return boxes;
}

} // namespace

auto PlaceBar(const BarSurroundings& among, float wide, float tall) -> Rect
{
    const auto places = PlacesBeside(among, wide, tall);
    const auto isOnSigns = [&](const Rect& bar) {
        return IsUnderSigns(among.graph, among.level, among.paneWidth, among.paneHeight, bar);
    };
    const auto isFree = [&](const Rect& bar) {
        return !Overlap(bar, among.around) && !isOnSigns(bar);
    };

    for (const auto boxesIn : {NodesIn, TitlesAndPinsIn})
    {
        const std::vector<Rect> covered = boxesIn(among);
        const auto best = std::ranges::find_if(places, [&](const Rect& bar) {
            const auto covers = [&](const Rect& box) { return Overlap(bar, box); };
            return isFree(bar) && std::ranges::none_of(covered, covers);
        });
        if (best != places.end())
            return *best;
    }

    const Rect& under = places[0];
    const Rect& over = places[1];
    const bool isUnderBetter = isFree(under) || (!isFree(over) && !isOnSigns(under));
    return isUnderBetter ? under : over;
}

} // namespace gv::app

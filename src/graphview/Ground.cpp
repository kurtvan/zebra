// Places on the ground. See Ground.hpp.

#include "graphview/Ground.hpp"

#include <algorithm>
#include <cmath>
#include <limits>
#include <utility>

namespace gv::graphview {

namespace {

constexpr float kBetween = 24.0f; // from node to node

/// Whether nothing that's taken is too near any of `wanted`, moved by this much.
auto IsClear(const std::vector<Rect>& wanted,
             const std::vector<Rect>& taken,
             float across,
             float up) -> bool
{
    constexpr float kTooNear = kBetween - 0.01f; // just far enough is fine
    const auto isBeside = [&](const Rect& box, const Rect& other) {
        const bool isApartAcross = box.left + across >= other.right + kTooNear ||
                                   box.right + across <= other.left - kTooNear;
        const bool isApartUp =
            box.bottom + up >= other.top + kTooNear || box.top + up <= other.bottom - kTooNear;
        return !isApartAcross && !isApartUp;
    };
    return std::ranges::none_of(wanted, [&](const Rect& box) {
        return std::ranges::any_of(taken, [&](const Rect& other) { return isBeside(box, other); });
    });
}

/// The groups round `level`, outermost first.
auto PathTo(const Graph& graph, int level) -> std::vector<std::string>
{
    const Level& inside = graph.levels[static_cast<std::size_t>(level)];
    if (inside.parent < 0)
        return {};

    NodeName group = NameOf(graph, Picked{inside.parent, inside.parentNode});
    group.path.push_back(std::move(group.node));
    return std::move(group.path);
}

/// The shortest first, one way or the other.
void SortByLength(std::vector<float>& ways)
{
    std::ranges::sort(ways, {}, [](float way) { return std::abs(way); });
}

} // namespace

auto GroundUnder(const Graph& graph, const PlacedLevel& level, const Ray& sight) -> GroundPlace
{
    const CanvasPlace at = OnCanvas(OnPlane(RayIn(Undone(level.frame), sight), 0.0f));
    return {PathTo(graph, level.level), {std::floor(at.x), std::floor(at.y)}};
}

auto BoundsOf(const Node& node) -> Rect
{
    return {node.centre.x - node.half.x, node.centre.y - node.half.y, node.centre.x + node.half.x,
            node.centre.y + node.half.y};
}

/// The nearest place is where it is, or against the side of one that's in the way, or in a corner
/// between two of them. So those are all there are to try.
auto WayToClear(const std::vector<Rect>& wanted, const std::vector<Rect>& taken) -> Vec3
{
    std::vector<float> across{0.0f}, up{0.0f};
    for (const Rect& box : wanted)
    {
        for (const Rect& other : taken)
        {
            across.push_back(other.right + kBetween - box.left);
            across.push_back(other.left - kBetween - box.right);
            up.push_back(other.top + kBetween - box.bottom);
            up.push_back(other.bottom - kBetween - box.top);
        }
    }
    SortByLength(across);
    SortByLength(up);

    Vec3 way{};
    float shortest = std::numeric_limits<float>::max();
    for (const float byAcross : across)
    {
        for (const float byUp : up)
        {
            const float length = std::hypot(byAcross, byUp);
            if (length >= shortest)
                break;
            if (!IsClear(wanted, taken, byAcross, byUp))
                continue;

            shortest = length;
            way = {byAcross, byUp, 0.0f};
            break;
        }
    }
    return way;
}

} // namespace gv::graphview

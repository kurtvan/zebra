// The ways a level's wires take. See WireRoutes.hpp.

#include "graphview/WireRoutes.hpp"

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <limits>
#include <optional>
#include <utility>

namespace gv::graphview {

namespace {

/// Those that are picked up and moved.
auto CarriedOn(const Level& level) -> std::vector<int>
{
    std::vector<int> carried;
    for (std::size_t node = 0; node < level.nodes.size(); ++node)
    {
        if (level.nodes[node].lift > 0.0f)
            carried.push_back(static_cast<int>(node));
    }
    return carried;
}

/// How far a way passes from the middle of `box`. Nullopt: it doesn't run through it.
auto DistanceThrough(const Way& way, const Rect& box) -> std::optional<float>
{
    const float middle = (box.left + box.right) * 0.5f;
    const float height = (box.bottom + box.top) * 0.5f;
    float nearest = std::numeric_limits<float>::max();
    bool runsThrough = false;

    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const auto [left, right] = std::minmax(way[i - 1].x, way[i].x);
        const auto [bottom, top] = std::minmax(way[i - 1].y, way[i].y);
        const bool isInIt =
            left <= box.right && right >= box.left && bottom <= box.top && top >= box.bottom;
        const float across = middle - std::clamp(middle, left, right);
        const float up = height - std::clamp(height, bottom, top);
        nearest = std::min(nearest, std::hypot(across, up));
        runsThrough = runsThrough || isInIt;
    }
    return runsThrough ? std::optional(nearest) : std::nullopt;
}

} // namespace

void RouteLevel(const SeenLevel& seen, WireRoutes& routes)
{
    WireRoutes now{.carried = CarriedOn(seen.level)};
    for (int node = 0; node < static_cast<int>(seen.level.nodes.size()); ++node)
        now.nodes.push_back(CoverOf(seen, node));
    for (const Wire& wire : seen.level.wires)
        now.wires.push_back(EndsOf(seen, wire, now.nodes));

    const bool isSame =
        routes.wires == now.wires && routes.nodes == now.nodes && routes.carried == now.carried;
    if (isSame)
        return;

    now.ways = RouteUnder(now.wires, now.nodes, now.carried);
    routes = std::move(now);
}

auto RouteUnder(const std::vector<WireEnds>& wires,
                const std::vector<Rect>& nodes,
                const std::vector<int>& carried) -> std::vector<Way>
{
    if (carried.empty())
        return RouteWires(wires, nodes);

    constexpr float kFar = std::numeric_limits<float>::infinity();
    std::vector<Rect> others = nodes;
    for (const int node : carried)
        others[static_cast<std::size_t>(node)] = {kFar, kFar, -kFar, -kFar}; // in nothing's way
    std::vector<Way> ways = RouteWires(wires, others);

    const auto isCarried = [&](int node) {
        return std::ranges::find(carried, node) != carried.end();
    };
    std::vector<WireEnds> own;
    std::vector<std::size_t> places;
    for (std::size_t i = 0; i < wires.size(); ++i)
    {
        if (!isCarried(wires[i].from) && !isCarried(wires[i].to))
            continue;

        own.push_back(wires[i]);
        places.push_back(i);
    }

    std::vector<Way> round = RouteWires(own, nodes);
    for (std::size_t i = 0; i < own.size(); ++i)
        ways[places[i]] = std::move(round[i]);
    return ways;
}

auto WiresThrough(const WireRoutes& routes, const Rect& box) -> std::vector<int>
{
    std::vector<std::pair<float, int>> found;
    for (std::size_t i = 0; i < routes.ways.size(); ++i)
    {
        const std::optional<float> distance = DistanceThrough(routes.ways[i], box);
        if (distance)
            found.emplace_back(*distance, static_cast<int>(i));
    }
    std::ranges::sort(found);

    std::vector<int> wires;
    for (const auto& [distance, wire] : found)
        wires.push_back(wire);
    return wires;
}

} // namespace gv::graphview

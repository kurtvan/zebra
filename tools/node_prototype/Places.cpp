// Nodes inside nodes inside the scene. See Places.hpp.

#include "Places.hpp"

#include <algorithm>
#include <limits>

namespace gv::prototype {

namespace {

constexpr float kLiftedBy = 30.0f;

/// A group's inside, on the back wall of its hollow.
auto FrameInside(const Node& group, const Mat4& body) -> Mat4
{
    const float scale = std::min((group.half.x - kGroupRim) * 2.0f / kInsideWidth,
                                 (group.half.y - kGroupRim) * 2.0f / kInsideHeight);
    const float height = -group.half.z + kFloorBehind * scale + 0.5f;
    return body * Moved({0.0f, 0.0f, height}) * Scaled(scale);
}

/// How open a group is: more as it fills the window, and only the one being looked at.
auto OpennessOf(const Node& group, const Mat4& body, const View& view) -> float
{
    const float scale = ScaleOf(body);
    const Vec3 half = group.half * scale;
    const float share =
        std::max(half.x * 2.0f / view.WidthSeen(), half.y * 2.0f / view.HeightSeen());

    const Vec3 off = PointAt(body, {}) - view.Now().at;
    const float aside = std::max(std::abs(off.x) / half.x, std::abs(off.y) / half.y);
    return SmoothStep(0.48f, 1.0f, share) * (1.0f - SmoothStep(0.9f, 1.15f, aside));
}

void PlaceLevel(const Graph& graph,
                const View& view,
                int index,
                const Mat4& frame,
                float shown,
                std::vector<PlacedLevel>& placed)
{
    PlacedLevel level{.level = index, .frame = frame, .shown = shown};
    const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(index)].nodes;

    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        const Mat4 body = frame * BodyOnLevel(nodes[i]);
        const bool canOpen = nodes[i].IsGroup() && nodes[i].side == Side::Front;
        const float open = canOpen ? OpennessOf(nodes[i], body, view) : 0.0f;
        level.nodes.push_back({static_cast<int>(i), body, open, nodes[i].side});
    }

    placed.push_back(level);
    for (const PlacedNode& node : level.nodes)
    {
        if (node.open <= 0.0f)
            continue;

        const Node& group = nodes[static_cast<std::size_t>(node.node)];
        PlaceLevel(graph, view, group.inside, FrameInside(group, node.body), node.open, placed);
    }
}

/// The frame a level has with every group facing the viewer and still.
auto SettledFrame(const Graph& graph, int index) -> Mat4
{
    const Level& level = graph.levels[static_cast<std::size_t>(index)];
    if (level.parent < 0)
        return {};

    const Level& parent = graph.levels[static_cast<std::size_t>(level.parent)];
    const Node& group = parent.nodes[static_cast<std::size_t>(level.parentNode)];
    return FrameInside(group, SettledFrame(graph, level.parent) * Moved(group.centre));
}

/// How far along `sight` (in shares of its length) it enters the box `half` round the origin, or
/// infinity.
auto EntersBoxAt(const Ray& sight, Vec3 half) -> float
{
    constexpr float kNever = std::numeric_limits<float>::infinity();
    float enters = 0.0f;
    float leaves = kNever;

    const auto cut = [&](float from, float along, float reach) {
        const float one = (-reach - from) / along;
        const float other = (reach - from) / along;
        enters = std::max(enters, std::min(one, other));
        leaves = std::min(leaves, std::max(one, other));
    };
    cut(sight.from.x, sight.along.x, half.x);
    cut(sight.from.y, sight.along.y, half.y);
    cut(sight.from.z, sight.along.z, half.z);

    return enters <= leaves ? enters : kNever;
}

} // namespace

auto FaceStrength(const PlacedNode& placed) -> float
{
    if (placed.side != Side::Front)
        return 0.0f;

    return 1.0f - SmoothStep(0.0f, 0.16f, placed.open);
}

auto ShowsSliders(const PlacedNode& placed) -> bool
{
    return FaceStrength(placed) > 0.5f;
}

auto BodyOnLevel(const Node& node) -> Mat4
{
    constexpr float kQuarter = 1.57079633f;
    const Vec3 centre = node.centre + Vec3{0.0f, 0.0f, node.lift * kLiftedBy};
    return Moved(centre) * Tipped(node.tip) *
           Turned(node.turn + static_cast<float>(node.side) * kQuarter);
}

auto PlaceNodes(const Graph& graph, const View& view) -> std::vector<PlacedLevel>
{
    std::vector<PlacedLevel> placed;
    PlaceLevel(graph, view, 0, {}, 1.0f, placed);
    return placed;
}

auto LevelInHand(const std::vector<PlacedLevel>& placed) -> const PlacedLevel&
{
    const PlacedLevel* inHand = &placed.front();
    for (const PlacedLevel& level : placed)
    {
        if (level.shown > 0.5f)
            inHand = &level;
    }
    return *inHand;
}

auto DepthInHand(const std::vector<PlacedLevel>& placed) -> float
{
    float depth = 0.0f;
    for (const PlacedLevel& level : placed)
        depth = Mix(depth, PointAt(level.frame, {}).z, level.shown);
    return depth;
}

auto LookAtLevel(const Graph& graph, const View& view, int level) -> Look
{
    const Mat4 frame = SettledFrame(graph, level);
    const float scale = ScaleOf(frame);
    const Level& shown = graph.levels[static_cast<std::size_t>(level)];
    if (shown.parent >= 0)
    {
        // A little inside the group's edge, so its rim is out of sight.
        const float distance =
            view.DistanceFor(kInsideWidth * scale, kInsideHeight * scale) * 0.96f;
        return {PointAt(frame, {}), distance};
    }

    Rect bounds{1e9f, 1e9f, -1e9f, -1e9f};
    for (const Node& node : shown.nodes)
    {
        bounds.left = std::min(bounds.left, node.centre.x - node.half.x);
        bounds.right = std::max(bounds.right, node.centre.x + node.half.x);
        bounds.bottom = std::min(bounds.bottom, node.centre.y - node.half.y);
        bounds.top = std::max(bounds.top, node.centre.y + node.half.y);
    }

    constexpr float kRoom = 1.14f;
    const Vec3 middle{(bounds.left + bounds.right) * 0.5f, (bounds.bottom + bounds.top) * 0.5f,
                      0.0f};
    const float width = (bounds.right - bounds.left) * kRoom;
    const float height = (bounds.top - bounds.bottom) * kRoom;
    return {middle, view.DistanceFor(width, height)};
}

auto NodeUnder(const Graph& graph, const PlacedLevel& level, const Ray& sight) -> Hit
{
    const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(level.level)].nodes;
    float nearest = std::numeric_limits<float>::infinity();
    Hit hit;

    for (const PlacedNode& placed : level.nodes)
    {
        const Ray local = RayIn(Undone(placed.body), sight);
        const float at = EntersBoxAt(local, nodes[static_cast<std::size_t>(placed.node)].half);
        if (at >= nearest)
            continue;

        nearest = at;
        hit = {placed.node, local.from + local.along * at};
    }
    return hit;
}

} // namespace gv::prototype

// Nodes inside nodes inside the scene. See Places.hpp.

#include "graphview/Places.hpp"

#include <algorithm>
#include <limits>

namespace gv::graphview {

namespace {

constexpr float kLiftedBy = 30.0f;

/// A group's inside, on the back wall of its hollow.
auto FrameInside(const Graph& graph, const Node& group, const Mat4& body) -> Mat4
{
    const Level& inside = graph.levels[static_cast<std::size_t>(group.inside)];
    const Rect face = FaceOf(group);
    const float scale = std::min((face.right - face.left - 2.0f * kGroupRim) / inside.width,
                                 (face.top - face.bottom - 2.0f * kGroupRim) / inside.height);
    const float up = (face.top + face.bottom) * 0.5f;
    const float height = -group.half.z + kWallBehind * scale;
    return body * Moved({0.0f, up, height}) * Scaled(scale) * Moved(inside.middle * -1.0f);
}

/// How open a group is: more as it fills the window, and only the one being looked at.
auto OpennessOf(const Node& group, const Mat4& body, const View& view) -> float
{
    const float scale = ScaleOf(body);
    const Rect face = FaceOf(group);
    const Vec3 half = Vec3{face.right, (face.top - face.bottom) * 0.5f, 0.0f} * scale;
    const float share =
        std::max(half.x * 2.0f / view.WidthSeen(), half.y * 2.0f / view.HeightSeen());

    const Vec3 off = PointAt(body, {0.0f, (face.top + face.bottom) * 0.5f, 0.0f}) - view.Now().at;
    const float aside = std::max(std::abs(off.x) / half.x, std::abs(off.y) / half.y);
    return SmoothStep(0.48f, 1.0f, share) * (1.0f - SmoothStep(0.9f, 1.15f, aside));
}

/// How squarely the side of a node that faces `out` of it faces the viewer.
auto FacesBy(Vec3 out, const Mat4& body, Vec3 towardViewer) -> float
{
    const Vec3 way = Along(body, out);
    return Dot(way, towardViewer) / Length(way);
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

    const Vec3 toward = view.TowardViewer();
    for (std::size_t i = 0; i < nodes.size(); ++i)
    {
        PlacedNode placedNode{.node = static_cast<int>(i), .body = frame * BodyOnLevel(nodes[i])};
        placedNode.front = FacesBy({0.0f, 0.0f, 1.0f}, placedNode.body, toward);
        placedNode.left = FacesBy({-1.0f, 0.0f, 0.0f}, placedNode.body, toward);
        if (nodes[i].IsGroup() && placedNode.front > kFacesEnough)
            placedNode.open = OpennessOf(nodes[i], placedNode.body, view);
        level.nodes.push_back(placedNode);
    }

    placed.push_back(level);
    for (const PlacedNode& node : level.nodes)
    {
        if (node.open <= 0.0f)
            continue;

        const Node& group = nodes[static_cast<std::size_t>(node.node)];
        PlaceLevel(graph, view, group.inside, FrameInside(graph, group, node.body), node.open,
                   placed);
    }
}

/// How far along `sight` (in shares of its length) it enters the box `half` round the origin, or
/// infinity.
auto EntersBoxAt(const Ray& sight, Vec3 half) -> float
{
    constexpr float kNever = std::numeric_limits<float>::infinity();
    float enters = 0.0f;
    float leaves = kNever;

    const auto cut = [&](float from, float along, float reach) {
        if (std::abs(along) < 1e-7f) // level with these two sides: between them, or a miss
        {
            leaves = std::abs(from) <= reach ? leaves : -1.0f;
            return;
        }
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

constexpr float kGroupRoom = 2.4f; // a group opens when it takes about half of the window

/// From where `part` of a level fills the window, with some room round it. The level's units are
/// `scale` of the world's.
auto DistanceToFit(const View& view, const Rect& part, float scale) -> float
{
    constexpr float kRoom = 1.14f;
    constexpr float kLeastWidth = 720.0f; // one node alone doesn't fill the window
    constexpr float kLeastHeight = 450.0f;
    const float width = std::max((part.right - part.left) * kRoom, kLeastWidth);
    const float height = std::max((part.top - part.bottom) * kRoom, kLeastHeight);
    return view.DistanceFor(width * scale, height * scale);
}

} // namespace

auto FaceStrength(const PlacedNode& placed) -> float
{
    return 1.0f - SmoothStep(0.0f, 0.16f, placed.open);
}

auto CanSlide(const PlacedNode& placed) -> bool
{
    return FaceStrength(placed) > 0.5f && placed.front > kFacesEnough;
}

auto CanWire(const PlacedNode& placed, bool isInput) -> bool
{
    constexpr float kHiddenFrom = -0.2f; // about where the body has covered them
    return (isInput ? placed.left : -placed.left) > kHiddenFrom;
}

auto IsTiny(const Node& node, float pixelsPerUnit) -> bool
{
    constexpr float kSmallestWidth = 26.0f; // pixels
    return pixelsPerUnit * node.half.x * 2.0f < kSmallestWidth;
}

auto IsReadable(float pixelsPerUnit) -> bool
{
    constexpr float kLeast = 0.15f; // capitals about four of the screen's own pixels tall
    return pixelsPerUnit >= kLeast;
}

auto IsScreenTiny(const Node& node, Screen shown, float pixelsPerUnit) -> bool
{
    constexpr float kLeastWide = 8.0f;
    if (shown != Screen::Picture)
        return IsTiny(node, pixelsPerUnit);

    return 2.0f * node.half.x * pixelsPerUnit < kLeastWide;
}

auto BodyOnLevel(const Node& node) -> Mat4
{
    const Vec3 centre = node.centre + Vec3{0.0f, 0.0f, node.lift * kLiftedBy};
    return Moved(centre) * Tipped(node.tip) * Turned(node.turn);
}

auto BoundsOf(const Level& level) -> Rect
{
    if (level.nodes.empty())
        return {};

    Rect bounds{1e9f, 1e9f, -1e9f, -1e9f};
    for (const Node& node : level.nodes)
    {
        bounds.left = std::min(bounds.left, node.centre.x - node.half.x);
        bounds.right = std::max(bounds.right, node.centre.x + node.half.x);
        bounds.bottom = std::min(bounds.bottom, node.centre.y - node.half.y);
        bounds.top = std::max(bounds.top, node.centre.y + node.half.y);
    }
    return bounds;
}

auto SettledFrame(const Graph& graph, int index) -> Mat4
{
    const Level& level = graph.levels[static_cast<std::size_t>(index)];
    if (level.parent < 0)
        return {};

    const Level& parent = graph.levels[static_cast<std::size_t>(level.parent)];
    const Node& group = parent.nodes[static_cast<std::size_t>(level.parentNode)];
    return FrameInside(graph, group, SettledFrame(graph, level.parent) * Moved(group.centre));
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
        const float distance = view.DistanceFor(shown.width * scale, shown.height * scale) * 0.96f;
        return {PointAt(frame, shown.middle), distance};
    }

    const Rect bounds = BoundsOf(shown);
    const Vec3 middle{(bounds.left + bounds.right) * 0.5f, (bounds.bottom + bounds.top) * 0.5f,
                      0.0f};
    return {middle, DistanceToFit(view, bounds, scale)};
}

auto LookAtNode(const Graph& graph, const View& view, const Picked& picked) -> Look
{
    const Mat4 frame = SettledFrame(graph, picked.level);
    const Level& level = graph.levels[static_cast<std::size_t>(picked.level)];
    const Node& node = level.nodes[static_cast<std::size_t>(picked.node)];

    const Vec3 half = node.half * (ScaleOf(frame) * kGroupRoom);
    const float nearest = view.DistanceFor(2.0f * half.x, 2.0f * half.y);
    const float furthest = std::max(nearest, LookAtLevel(graph, view, picked.level).distance);
    return {PointAt(frame, node.centre), std::clamp(view.Now().distance, nearest, furthest)};
}

auto LookAtPart(const Graph& graph, const View& view, int level, const Rect& part) -> Look
{
    const Mat4 frame = SettledFrame(graph, level);
    const float scale = ScaleOf(frame);
    float distance = DistanceToFit(view, part, scale);

    for (const Node& node : graph.levels[static_cast<std::size_t>(level)].nodes)
    {
        const bool isIn = node.centre.x > part.left && node.centre.x < part.right &&
                          node.centre.y > part.bottom && node.centre.y < part.top;
        const Vec3 half = node.half * (scale * kGroupRoom);
        if (node.IsGroup() && isIn)
            distance = std::max(distance, view.DistanceFor(2.0f * half.x, 2.0f * half.y));
    }

    const Vec3 middle{(part.left + part.right) * 0.5f, (part.bottom + part.top) * 0.5f, 0.0f};
    return {PointAt(frame, middle), distance};
}

auto FindLevelAgain(const Graph& was, int level, const Graph& now) -> int
{
    const Level& before = was.levels[static_cast<std::size_t>(level)];
    if (before.parent < 0)
        return 0;

    const Picked group = FindAgain(was, {before.parent, before.parentNode}, now);
    if (group.node < 0)
        return -1;

    const Level& around = now.levels[static_cast<std::size_t>(group.level)];
    return around.nodes[static_cast<std::size_t>(group.node)].inside;
}

auto FindAgain(const Graph& was, const Picked& picked, const Graph& now) -> Picked
{
    if (picked.node < 0)
        return {};

    const int level = FindLevelAgain(was, picked.level, now);
    if (level < 0)
        return {};

    const Level& before = was.levels[static_cast<std::size_t>(picked.level)];
    const std::string& id = before.nodes[static_cast<std::size_t>(picked.node)].id;
    const std::vector<Node>& nodes = now.levels[static_cast<std::size_t>(level)].nodes;
    const auto same = std::ranges::find(nodes, id, &Node::id);
    return same != nodes.end() ? Picked{level, static_cast<int>(same - nodes.begin())} : Picked{};
}

auto FindNode(const Graph& graph, const NodeName& name) -> Picked
{
    const auto findOn = [&](int level, const std::string& id) {
        const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(level)].nodes;
        const auto found = std::ranges::find(nodes, id, &Node::id);
        return found != nodes.end() ? static_cast<int>(found - nodes.begin()) : -1;
    };

    int level = 0;
    for (const std::string& id : name.path)
    {
        const int group = findOn(level, id);
        if (group < 0)
            return {};

        level = graph.levels[static_cast<std::size_t>(level)]
                    .nodes[static_cast<std::size_t>(group)]
                    .inside;
        if (level < 0)
            return {};
    }

    const int node = findOn(level, name.node);
    return node >= 0 ? Picked{level, node} : Picked{};
}

auto NameOf(const Graph& graph, const Picked& picked) -> NodeName
{
    const Level& level = graph.levels[static_cast<std::size_t>(picked.level)];
    const std::string& id = level.nodes[static_cast<std::size_t>(picked.node)].id;
    if (id == kInputsNode || id == kOutputsNode)
        return NameOf(graph, {level.parent, level.parentNode});

    NodeName name{.node = id};
    if (level.parent < 0)
        return name;

    NodeName group = NameOf(graph, {level.parent, level.parentNode});
    name.path = std::move(group.path);
    name.path.push_back(std::move(group.node));
    return name;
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

} // namespace gv::graphview

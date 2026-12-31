// Finds the fronts that lie flat in the window. See Fronts.hpp.

#include "graphview/Fronts.hpp"

#include "graphview/Trail.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gv::graphview {

namespace {

/// Below this many points in a unit, a control's letters are too small to read.
constexpr float kLeastScale = 0.4f;

/// A node in the window, with what tells whether its front is clear.
struct Outline {
    Front front{};
    float height{0.0f}; //!< How near the viewer its front is.
};

/// How many points in a unit a node's front has in the window, by its width and by its height.
/// Turned or tipped, it's not as many as one that lies flat.
struct Scales {
    float across{0.0f}, up{0.0f};
};

class WindowPlaces
{
public:
    WindowPlaces(const View& view, float width, float height)
        : m_view(view)
        , m_width(width)
        , m_height(height)
    {
    }

    /// Points in a unit of what lies flat to the viewer.
    auto FullScale() const -> float
    {
        return m_height / m_view.HeightSeen();
    }

    auto Of(const Mat4& body, Vec3 point) const -> Vec3
    {
        const Vec3 at = m_view.InWindow(PointAt(body, point));
        return {(at.x + 1.0f) * 0.5f * m_width, (at.y + 1.0f) * 0.5f * m_height, 0.0f};
    }

    auto BoxOf(const Mat4& body, Vec3 half) const -> Rect
    {
        constexpr float kFar = std::numeric_limits<float>::max();
        Rect box{kFar, kFar, -kFar, -kFar};
        for (int corner = 0; corner < 8; ++corner)
        {
            const Vec3 at = Of(body, {(corner & 1) != 0 ? half.x : -half.x,
                                      (corner & 2) != 0 ? half.y : -half.y,
                                      (corner & 4) != 0 ? half.z : -half.z});
            box = {std::min(box.left, at.x), std::min(box.bottom, at.y), std::max(box.right, at.x),
                   std::max(box.top, at.y)};
        }
        return box;
    }

    auto ScalesOf(const Mat4& body, Vec3 half) const -> Scales
    {
        const Vec3 low = Of(body, {-half.x, -half.y, half.z});
        const Vec3 high = Of(body, {half.x, half.y, half.z});
        return {(high.x - low.x) / (2.0f * half.x), (high.y - low.y) / (2.0f * half.y)};
    }

private:
    const View& m_view;
    float m_width, m_height;
};

auto OutlineIn(const WindowPlaces& window, const Node& node, const PlacedNode& placed) -> Outline
{
    constexpr float kAsGoodAsStraight = 0.0005f;                  // of its size: about 2 degrees
    const float full = window.FullScale() * ScaleOf(placed.body); // smaller in a group
    const Scales scales = window.ScalesOf(placed.body, node.half);
    const auto isFull = [&](float scale) {
        return std::abs(scale - full) < kAsGoodAsStraight * full;
    };

    return {.front = {.node = placed.node,
                      .box = window.BoxOf(placed.body, node.half),
                      .scale = full,
                      .isStraight = isFull(scales.across) && isFull(scales.up)},
            .height = PointAt(placed.body, {0.0f, 0.0f, node.half.z}).z};
}

/// Whether `other` lies over `one`. A turned one that's in its way might, so that counts too.
auto IsOver(const Outline& other, const Outline& one) -> bool
{
    if (!Overlap(other.front.box, one.front.box))
        return false;

    return !other.front.isStraight || other.height > one.height;
}

} // namespace

auto Overlap(const Rect& one, const Rect& other) -> bool
{
    return one.left < other.right && other.left < one.right && one.bottom < other.top &&
           other.bottom < one.top;
}

auto Around(const Rect& one, const Rect& other) -> Rect
{
    return {std::min(one.left, other.left), std::min(one.bottom, other.bottom),
            std::max(one.right, other.right), std::max(one.top, other.top)};
}

auto FrontsOf(const Graph& graph,
              const PlacedLevel& level,
              const View& view,
              float windowWidth,
              float windowHeight) -> std::vector<Front>
{
    const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(level.level)].nodes;
    const WindowPlaces window(view, windowWidth, windowHeight);
    const Rect whole{0.0f, 0.0f, windowWidth, windowHeight};

    std::vector<Outline> outlines;
    for (const PlacedNode& placed : level.nodes)
        outlines.push_back(OutlineIn(window, nodes[static_cast<std::size_t>(placed.node)], placed));

    std::vector<Front> fronts;
    for (std::size_t i = 0; i < outlines.size(); ++i)
    {
        const Outline& one = outlines[i];
        const PlacedNode& placed = level.nodes[i];
        const bool canBeRead = one.front.scale >= kLeastScale && FaceStrength(placed) > 0.99f &&
                               !nodes[static_cast<std::size_t>(placed.node)].isCollapsed;
        const bool isInWindow = Overlap(one.front.box, whole);

        fronts.push_back(one.front);
        fronts.back().isClear = one.front.isStraight && canBeRead && isInWindow &&
                                std::ranges::none_of(outlines, [&](const Outline& other) {
                                    return &other != &one && IsOver(other, one);
                                });
    }
    return fronts;
}

auto ControlBoxIn(const Front& front, const Node& node, int row) -> Rect
{
    const Rect on = ControlBoxOf(node, row);
    const float left = front.box.left + (on.left + node.half.x) * front.scale;
    const float top = front.box.top - (node.half.y - on.top) * front.scale;
    return {left, top - (on.top - on.bottom) * front.scale,
            left + (on.right - on.left) * front.scale, top};
}

auto IsUnderSigns(const Graph& graph,
                  int level,
                  float windowWidth,
                  float windowHeight,
                  const Rect& box) -> bool
{
    const std::vector<TrailStep> trail = TrailTo(graph, level, windowHeight);
    return Overlap(TurnButton(windowWidth), box) ||
           std::ranges::any_of(trail,
                               [&](const TrailStep& step) { return Overlap(step.box, box); });
}

} // namespace gv::graphview

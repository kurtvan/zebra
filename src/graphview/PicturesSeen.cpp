// Finds the pictures that can be seen. See PicturesSeen.hpp.

#include "graphview/PicturesSeen.hpp"

#include "graphview/Figures.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

/// The picture on a node's screen, or null.
auto PictureOn(const Graph& graph, int level, int node) -> const std::string*
{
    const ScreenShown shown = ScreenShownBy(graph, level, node);
    if (shown.screen != Screen::Picture)
        return nullptr;

    const Level& on = graph.levels[static_cast<std::size_t>(shown.level)];
    return &on.nodes[static_cast<std::size_t>(shown.node)].picture;
}

/// What a node's screen covers of the window, however it's turned.
auto ScreenInWindow(const View& view, const Node& node, const Mat4& body) -> Rect
{
    const Rect face = ScreenOf(node);
    Rect cover{1e9f, 1e9f, -1e9f, -1e9f};
    for (const float x : {face.left, face.right})
    {
        for (const float y : {face.bottom, face.top})
        {
            const Vec3 at = view.InWindow(PointAt(body, {x, y, node.half.z + kAboveFace}));
            cover = {std::min(cover.left, at.x), std::min(cover.bottom, at.y),
                     std::max(cover.right, at.x), std::max(cover.top, at.y)};
        }
    }
    return cover;
}

auto IsInWindow(const Rect& cover) -> bool
{
    return cover.right > -1.0f && cover.left < 1.0f && cover.top > -1.0f && cover.bottom < 1.0f;
}

} // namespace

auto ScreenStrength(const Node& node, const PlacedNode& placed) -> float
{
    if (node.isCollapsed || placed.front <= kEdgeOn)
        return 0.0f;

    // A place in big pixels is either there or not, so there it's gone sooner than the face.
    const float strength = 2.0f * FaceStrength(placed) - 1.0f;
    return strength > 0.01f ? strength : 0.0f;
}

auto SeePictures(const Graph& graph, const View& view, float pixelsHigh) -> std::vector<PictureSeen>
{
    std::vector<PictureSeen> seen;
    for (const PlacedLevel& level : PlaceNodes(graph, view))
    {
        const std::vector<Node>& nodes = graph.levels[static_cast<std::size_t>(level.level)].nodes;
        for (const PlacedNode& placed : level.nodes)
        {
            const Node& node = nodes[static_cast<std::size_t>(placed.node)];
            const float pixelsPerUnit = ScaleOf(placed.body) / view.HeightSeen() * pixelsHigh;
            const std::string* picture = PictureOn(graph, level.level, placed.node);
            const bool hasPicture = picture != nullptr && !picture->empty();
            const bool isShown = hasPicture && ScreenStrength(node, placed) > 0.0f &&
                                 !IsScreenTiny(node, Screen::Picture, pixelsPerUnit);
            if (!isShown)
                continue;

            const Rect cover = ScreenInWindow(view, node, placed.body);
            if (IsInWindow(cover))
                seen.push_back({*picture, cover});
        }
    }
    return seen;
}

auto PictureUnder(const Graph& graph, const View& view, float across, float up) -> std::string
{
    const std::vector<PlacedLevel> placed = PlaceNodes(graph, view);
    const PlacedLevel& level = LevelInHand(placed);
    const Hit hit = NodeUnder(graph, level, view.Sight(across, up));
    const std::string* picture = hit.node >= 0 ? PictureOn(graph, level.level, hit.node) : nullptr;
    return picture != nullptr ? *picture : std::string();
}

} // namespace gv::graphview

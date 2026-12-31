// The 3D graph's Arrange. See Graph3DArrange.hpp.

#include "app/Graph3DArrange.hpp"

#include "app/CanvasNodeSize.hpp"
#include "graphview/Fronts.hpp"
#include "graphview/Ground.hpp"
#include "graphview/LayOut.hpp"
#include "model/Groups.hpp"

#include <algorithm>
#include <cmath>
#include <numeric>

namespace gv::app {

using graphview::Rect;

namespace {

using Places = std::map<std::string, model::Vec2>;

auto IsAmong(const std::vector<std::string>& nodes, const std::string& id) -> bool
{
    return std::ranges::find(nodes, id) != nodes.end();
}

/// What a node covers of its level.
auto BoxAt(model::Vec2 at, const model::ArrangeSize& size) -> Rect
{
    const graphview::Vec3 topLeft = graphview::OnLevel({at.x, at.y});
    const graphview::Vec3 corner = graphview::OnLevel({at.x + size.width, at.y + size.height});
    return {topLeft.x, corner.y, corner.x, topLeft.y};
}

auto SizeOf(const NodeSizes& sizes, const std::string& id) -> model::ArrangeSize
{
    const auto found = sizes.find(id);
    return found != sizes.end() ? found->second : model::ArrangeSize{};
}

/// To a whole number, and never less far: that could be too near again.
auto RoundedAway(float way) -> float
{
    constexpr float kExact = 0.01f;
    return std::copysign(std::ceil(std::abs(way) - kExact), way);
}

/// How far the arranged nodes have to move, all together, to be clear of those that stay. One that
/// stays in a gap between them isn't in the way.
auto WayAside(const model::Graph& level, const Places& places, const NodeSizes& sizes)
    -> model::Vec2
{
    std::vector<Rect> staying, arranged;
    for (const model::Node& node : level.nodes)
    {
        const auto place = places.find(node.id);
        const bool isArranged = place != places.end();
        const model::Vec2 at = isArranged ? place->second : model::Vec2{node.x, node.y};
        (isArranged ? arranged : staying).push_back(BoxAt(at, SizeOf(sizes, node.id)));
    }

    const bool isInTheWay = std::ranges::any_of(arranged, [&](const Rect& box) {
        return std::ranges::any_of(staying, [&](const Rect& other) { return Overlap(box, other); });
    });
    if (!isInTheWay)
        return {};

    // As one box: node by node there would be far too many ways to try in a big scene.
    const Rect all =
        std::accumulate(arranged.begin(), arranged.end(), arranged.front(), graphview::Around);
    const graphview::CanvasPlace way = graphview::OnCanvas(graphview::WayToClear({all}, staying));
    return {RoundedAway(way.x), RoundedAway(way.y)};
}

} // namespace

auto MeasureForBoth(const std::vector<std::string>& path,
                    NodeContext& app,
                    const BlockScreens& screens) -> NodeSizes
{
    const model::Graph* level = model::GraphInside(app.SceneGraph(), path);
    if (level == nullptr)
        return {};

    const graphview::Graph shown = graphview::LayOut(ReadSceneBlocks(app, screens));
    NodeSizes sizes;
    for (const model::Node& node : level->nodes)
    {
        model::ArrangeSize size = MeasureCanvasNode(node, *level, screens.areOn, app);
        const graphview::Picked block = FindNode(shown, {path, node.id});
        if (block.node >= 0)
        {
            const graphview::Level& on = shown.levels[static_cast<std::size_t>(block.level)];
            const Rect box = BoundsOf(on.nodes[static_cast<std::size_t>(block.node)]);
            const graphview::CanvasPlace extent =
                graphview::OnCanvas({box.right - box.left, box.bottom - box.top, 0.f});
            size = {std::max(size.width, extent.x), std::max(size.height, extent.y)};
        }
        sizes[node.id] = {std::ceil(size.width), std::ceil(size.height)};
    }
    return sizes;
}

auto PlaceArranged(const model::Graph& level,
                   const std::vector<std::string>& nodes,
                   const NodeSizes& sizes) -> Places
{
    model::Graph part = level;
    std::erase_if(part.nodes, [&](const model::Node& node) { return !IsAmong(nodes, node.id); });
    for (model::Node& node : part.nodes) // on whole points, so a second time moves nothing
    {
        node.x = std::round(node.x);
        node.y = std::round(node.y);
    }

    Places places = model::ArrangeLayered(part, sizes);
    for (auto& [id, at] : places)
        at = {std::round(at.x), std::round(at.y)};

    const model::Vec2 aside = WayAside(level, places, sizes);
    for (auto& [id, at] : places)
        at = {at.x + aside.x, at.y + aside.y};
    return places;
}

void Arrange(const ToArrange& what, NodeContext& app, const BlockScreens& screens)
{
    const model::Graph* level = model::GraphInside(app.SceneGraph(), what.path);
    if (level == nullptr)
        return;

    const Places places =
        PlaceArranged(*level, what.nodes, MeasureForBoth(what.path, app, screens));
    const bool isInPlace = std::ranges::none_of(places, [&](const auto& place) {
        const model::Node& node = *level->Find(place.first);
        return place.second != model::Vec2{node.x, node.y};
    });
    if (isInPlace)
        return;

    const auto move = [&](model::Graph& scene) {
        model::Graph& inside = *model::GraphInside(scene, what.path);
        for (const auto& [id, at] : places)
        {
            model::Node& node = *inside.Find(id);
            node.x = at.x;
            node.y = at.y;
        }
    };
    app.EditGraph(move, "Arrange");
}

} // namespace gv::app

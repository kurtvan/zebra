// Looks of turned nodes on the wires' plane. See Seen.hpp.

#include "graphview/Seen.hpp"

#include "graphview/Trail.hpp"

#include <algorithm>
#include <cmath>

namespace gv::graphview {

namespace {

constexpr float kTagFromNode = 8.0f;
constexpr float kHalfTag = 11.5f;

auto TagWidth(const std::string& name) -> float
{
    return WidthOf(name, kTagSize) + 2.0f * kTagPadding;
}

auto NodeAt(const SeenLevel& seen, int node) -> const Node&
{
    return seen.level.nodes[static_cast<std::size_t>(node)];
}

auto PinOn(const Node& node, const Pin& pin) -> Vec3
{
    return pin.isInput ? InputPin(node, pin.row) : OutputPin(node, pin.row);
}

auto IsTurned(const Node& node) -> bool
{
    return node.turn != 0.0f || node.tip != 0.0f;
}


} // namespace

auto SeeLevel(const Graph& graph, const PlacedLevel& placed, const View& view) -> SeenLevel
{
    return {.level = graph.levels[static_cast<std::size_t>(placed.level)],
            .placed = placed,
            .toward = view.TowardViewer()};
}

auto AtHeight(Vec3 point, Vec3 toward, float z) -> Vec3
{
    return point + toward * ((z - point.z) / toward.z);
}

auto PlaceOf(const SeenLevel& seen, const Pin& pin) -> Vec3
{
    const Node& node = NodeAt(seen, pin.node);
    return PointAt(BodyOnLevel(node), PinOn(node, pin));
}

auto EndOf(const SeenLevel& seen, const Pin& pin) -> Vec3
{
    const Node& node = NodeAt(seen, pin.node);
    const Vec3 out{pin.isInput ? -kPinHalf : kPinHalf, 0.0f, 0.0f};
    return PointAt(BodyOnLevel(node), PinOn(node, pin) + out);
}

auto IsBackwards(const SeenLevel& seen, int node) -> bool
{
    return seen.placed.nodes[static_cast<std::size_t>(node)].front < -kEdgeOn;
}

auto OutlineOf(const SeenLevel& seen, int node) -> Rect
{
    const Node& shown = NodeAt(seen, node);
    const Vec3 centre = shown.centre;
    const Vec3 half = shown.half;
    if (!IsTurned(shown))
        return {centre.x - half.x, centre.y - half.y, centre.x + half.x, centre.y + half.y};

    const Mat4 body = BodyOnLevel(shown);
    Rect outline{1e9f, 1e9f, -1e9f, -1e9f};
    for (const float x : {-half.x, half.x})
        for (const float y : {-half.y, half.y})
            for (const float z : {-half.z, half.z})
            {
                const Vec3 corner = AtHeight(PointAt(body, {x, y, z}), seen.toward, kWirePlane);
                outline.left = std::min(outline.left, corner.x);
                outline.right = std::max(outline.right, corner.x);
                outline.bottom = std::min(outline.bottom, corner.y);
                outline.top = std::max(outline.top, corner.y);
            }
    return outline;
}

auto ShowsSide(const SeenLevel& seen, int node) -> bool
{
    const PlacedNode& placed = seen.placed.nodes[static_cast<std::size_t>(node)];
    return NodeAt(seen, node).turn != 0.0f && std::abs(placed.left) > std::abs(placed.front);
}

auto TagsOf(const SeenLevel& seen, int node) -> std::vector<Tag>
{
    if (!ShowsSide(seen, node))
        return {};

    const bool namesInputs = seen.placed.nodes[static_cast<std::size_t>(node)].left > 0.0f;
    const Rect outline = OutlineOf(seen, node);
    const bool isFirstOnLeft = namesInputs != IsBackwards(seen, node);
    std::vector<Tag> tags;
    for (const Pin& pin : PinsOf(seen.level, node))
    {
        if (pin.isInput != namesInputs)
            continue;

        const Row* row = pin.row >= 0
                             ? &NodeAt(seen, node).rows[static_cast<std::size_t>(pin.row)]
                             : nullptr;
        const bool isOnOtherSide = row != nullptr && !row->isHidden && row->isInSecondColumn;
        const bool isOnLeft = isFirstOnLeft != isOnOtherSide;
        const std::string name = NameOf(seen.level, pin);
        const float wide = TagWidth(name);
        const float left =
            isOnLeft ? outline.left - kTagFromNode - wide : outline.right + kTagFromNode;
        const float middle = AtHeight(PlaceOf(seen, pin), seen.toward, kWirePlane).y;
        tags.push_back({pin, name, {left, middle - kHalfTag, left + wide, middle + kHalfTag}});
    }
    return tags;
}

auto TitleTagOf(const SeenLevel& seen, int node) -> Tag
{
    const Rect outline = OutlineOf(seen, node);
    const std::string& title = NodeAt(seen, node).title;
    const float middle = (outline.left + outline.right) * 0.5f;
    const float half = TagWidth(title) * 0.5f;
    const float bottom = outline.top + kTagFromNode;
    return {.name = title, .box = {middle - half, bottom, middle + half, bottom + 2.0f * kHalfTag}};
}

auto CoverOf(const SeenLevel& seen, int node) -> Rect
{
    Rect cover = OutlineOf(seen, node);
    for (const Tag& tag : TagsOf(seen, node))
    {
        cover.left = std::min(cover.left, tag.box.left);
        cover.right = std::max(cover.right, tag.box.right);
    }
    return cover;
}

} // namespace gv::graphview

// Which pin a press takes a wire from, or a wire goes in when it's let go. The same rule says
// which one stands out under the pointer. See Hands.hpp.

#include "graphview/Hands.hpp"

#include <algorithm>
#include <cmath>
#include <limits>

namespace gv::graphview {

namespace {

/// Whether another node, the one at `hit`, lies over the pin.
auto IsBehindNode(const SeenLevel& seen, const Pin& pin, const Hit& hit) -> bool
{
    if (hit.node < 0 || hit.node == pin.node)
        return false;

    const Node& over = seen.level.nodes[static_cast<std::size_t>(hit.node)];
    return PointAt(BodyOnLevel(over), hit.onFace).z > PlaceOf(seen, pin).z;
}

} // namespace

auto Hands::PinToTake(Pointer at) const -> std::optional<Pin>
{
    if (m_holding != Holding::Nothing || IsOnSigns(at))
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    return PinToTake(LevelInHand(placed), at);
}

/// From afar the node's own output is within reach of the collapse mark: right on the mark, the
/// press is the mark's.
auto Hands::PinToTake(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>
{
    const std::optional<Wish> click = ClickAt(level, at);
    const bool isOnMark = click && !HeadingAt(level, at); // or on the button beside it
    return isOnMark ? std::nullopt : PinUnder(level, at);
}

auto Hands::DescribePinToTake(Pointer at) const -> std::string
{
    const std::optional<Pin> pin = PinToTake(at);
    if (!pin)
        return {};

    return DescribePin(m_graph.levels[static_cast<std::size_t>(LevelHere())], *pin);
}

auto Hands::LightPinToTake(Pointer at, Vec3 lifted) -> bool
{
    const std::optional<Pin> pin = PinToTake(at);
    if (!pin)
        return false;

    const int here = LevelHere();
    const Level& level = m_graph.levels[static_cast<std::size_t>(here)];
    const int wire = pin->isInput ? WireInto(level, *pin) : -1;
    m_lit.push_back({.level = here, .wire = wire, .pins = {*pin}, .colour = lifted});
    return true;
}

/// The row on the level being worked in that a press there would use. Nullopt: it's for something
/// else.
auto Hands::RowToTake(Pointer at) const -> std::optional<SliderInHand>
{
    if (m_holding != Holding::Nothing || IsOnSigns(at) || PinToTake(at))
        return std::nullopt;

    const std::vector<PlacedLevel> placed = PlaceNodes(m_graph, m_view);
    const PlacedLevel& level = LevelInHand(placed);
    const std::optional<FrontHit> front = FrontAt(level, at);
    if (!front)
        return std::nullopt;

    const std::optional<SliderInHand> slider = TakeSliderAt(level, front->hit);
    if (slider)
        return slider;

    const int heading = HeadingUnder(*front->node, front->hit.onFace);
    if (heading < 0)
        return std::nullopt;

    return SliderInHand{.node = {level.level, front->hit.node}, .place = {.row = heading}};
}

auto Hands::LightRowToTake(const std::optional<Pointer>& free) -> bool
{
    std::optional<SliderInHand> taken = m_holding == Holding::Slider ? m_slider : std::nullopt;
    if (!taken && free)
        taken = RowToTake(*free);
    if (!taken)
        return false;

    Level& level = m_graph.levels[static_cast<std::size_t>(taken->node.level)];
    Node& node = level.nodes[static_cast<std::size_t>(taken->node.node)];
    Row& row = node.rows[static_cast<std::size_t>(taken->place.row)];
    (taken->place.isAmount ? row.isAmountLit : row.isLit) = true;
    return true;
}

/// Takes a wire from the pin, and holds its other end at the pointer.
void Hands::TakePin(const PlacedLevel& level, const Pin& pin, Pointer at)
{
    m_wire = TakeWire(m_graph.levels[static_cast<std::size_t>(level.level)], level.level, pin);
    m_holding = Holding::Wire;
    DragWire(at);
}

/// On a pin's name tag it's always that one.
auto Hands::PinUnder(const PlacedLevel& level, Pointer at) const -> std::optional<Pin>
{
    const SeenLevel seen = SeeLevel(m_graph, level, m_view);
    const Vec3 onPlane = OnWires(level, at);

    for (const PlacedNode& node : level.nodes)
    {
        if (!HasPinsToSee(seen, node))
            continue;

        for (const Tag& tag : TagsOf(seen, node.node))
        {
            if (Contains(tag.box, {onPlane.x, onPlane.y}))
                return tag.pin;
        }
    }
    return NearestPin(seen, at);
}

/// If it's within its reach: so two that are close share the way between them, also if one of them
/// can't be taken.
auto Hands::NearestPin(const SeenLevel& seen, Pointer at) const -> std::optional<Pin>
{
    const Hit hit = NodeUnder(m_graph, seen.placed, SightAt(at));
    std::optional<Pin> nearest;
    float least = std::numeric_limits<float>::infinity();

    for (const PlacedNode& node : seen.placed.nodes)
    {
        for (const Pin& pin : PinsOf(seen.level, node.node))
        {
            if (!CanWire(node, pin.isInput))
                continue; // on a side that's turned away

            const Pointer middle = InPoints(seen.placed, PlaceOf(seen, pin));
            const float off = std::hypot(at.x - middle.x, at.y - middle.y);
            if (off >= least || IsBehindNode(seen, pin, hit))
                continue;

            least = off;
            nearest = pin;
        }
    }

    const bool isTaken =
        nearest && CanTake(seen, *nearest) && least <= ReachOf(seen, *nearest, hit);
    return isTaken ? nearest : std::nullopt;
}

/// Most on open ground, and most of all for an output. Over a node, its own or another, there are
/// other things to press: a title and a slider keep their presses, and a node that's too small to
/// show its pins all of them.
auto Hands::ReachOf(const SeenLevel& seen, const Pin& pin, const Hit& hit) const -> float
{
    constexpr float kFromOutput = 20.0f; // points, from the pin's edge
    constexpr float kFromInput = 12.0f;
    constexpr float kOverNode = 14.0f; // from its middle

    const PlacedNode& placed = seen.placed.nodes[static_cast<std::size_t>(pin.node)];
    const float edge = kPinHalf * PointsPerUnit(placed);
    if (hit.node < 0)
        return edge + (pin.isInput ? kFromInput : kFromOutput);
    if (!HasPinsToSee(seen, placed))
        return 0.0f;

    // A wire that's let go there is only for the pin.
    const bool isForOther = m_holding != Holding::Wire && IsForOther(seen, pin, hit);
    return isForOther ? edge : std::max(edge, kOverNode);
}

/// Whether a press there is for what's on the node: its title, which moves it, a heading, a
/// slider or a control. Only where a slider ends beside its own pin, by the node's side, is it
/// the pin's. On one that's too small to read, every press is for moving it.
auto Hands::IsForOther(const SeenLevel& seen, const Pin& pin, const Hit& hit) const -> bool
{
    constexpr float kBySide = 13.0f; // so far in from it
    const Node& node = seen.level.nodes[static_cast<std::size_t>(hit.node)];
    const bool isOwn = hit.node == pin.node;
    const PlacedNode& placed = seen.placed.nodes[static_cast<std::size_t>(hit.node)];
    if (isOwn && !IsReadable(PointsPerUnit(placed) / m_pixel))
        return true;

    const bool isOnTitle = hit.onFace.y > node.half.y - kTitleTall;
    if (isOwn && isOnTitle && pin.row >= 0)
        return true;

    const bool isOnWords = IsOnControl(node, hit.onFace) || HeadingUnder(node, hit.onFace) >= 0;
    if (hit.IsOnFront(node) && isOnWords)
        return true;

    const std::optional<SliderInHand> slider = TakeSliderAt(seen.placed, hit);
    const bool isBySide = std::abs(hit.onFace.x) > node.half.x - kBySide;
    const bool isOwnSlider = isOwn && slider && slider->place.row == pin.row;
    return slider && !(isOwnSlider && isBySide);
}

/// A node that's too small to show its pins still has its own output, while it can be told from
/// the ground.
auto Hands::CanTake(const SeenLevel& seen, const Pin& pin) const -> bool
{
    constexpr float kSmallestWide = 8.0f; // pixels
    const PlacedNode& placed = seen.placed.nodes[static_cast<std::size_t>(pin.node)];
    const bool isOwnOutput = !pin.isInput && pin.row < 0;
    const bool isBigEnough = PixelsWide(seen, placed) >= kSmallestWide;
    return HasPinsToSee(seen, placed) || (isOwnOutput && isBigEnough);
}

/// Whether a node is big enough on the screen for its pins to be drawn.
auto Hands::HasPinsToSee(const SeenLevel& seen, const PlacedNode& placed) const -> bool
{
    return !IsTiny(seen.level.nodes[static_cast<std::size_t>(placed.node)],
                   PointsPerUnit(placed) / m_pixel);
}

auto Hands::PixelsWide(const SeenLevel& seen, const PlacedNode& placed) const -> float
{
    const Node& node = seen.level.nodes[static_cast<std::size_t>(placed.node)];
    return 2.0f * node.half.x * PointsPerUnit(placed) / m_pixel;
}

auto Hands::PointsPerUnit(const PlacedNode& placed) const -> float
{
    return ScaleOf(placed.body) / m_view.HeightSeen() * m_height;
}

} // namespace gv::graphview

// Right-angled wires. See Route.hpp.

#include "Route.hpp"

#include "Places.hpp"

#include <algorithm>
#include <cstddef>

namespace gv::prototype {

namespace {

constexpr float kStub = 26.0f;       // how far a wire goes straight out of a pin before it may turn
constexpr float kRoomByNode = 16.0f; // between a wire and a node it passes
constexpr float kBetweenWires = 12.0f;

/// What one straight piece covers.
auto CoverOf(Vec3 from, Vec3 to) -> Rect
{
    return {std::min(from.x, to.x), std::min(from.y, to.y), std::max(from.x, to.x),
            std::max(from.y, to.y)};
}

auto Overlap(const Rect& a, const Rect& b, float room) -> bool
{
    return a.left < b.right + room && b.left < a.right + room && a.bottom < b.top + room &&
           b.bottom < a.top + room;
}

/// Along, up or down at `middle`, and along.
auto WayAcrossAt(const WireEnds& wire, float middle) -> Way
{
    const Vec3 start = wire.start;
    return {start, {middle, start.y, start.z}, {middle, wire.end.y, start.z}, wire.end};
}

/// Out, up or down to `height`, across there, and in from the end's left.
auto WayOverAt(const WireEnds& wire, float height) -> Way
{
    const Vec3 start = wire.start;
    const Vec3 end = wire.end;
    return {start,
            {wire.leaves, start.y, start.z},
            {wire.leaves, height, start.z},
            {wire.arrives, height, start.z},
            {wire.arrives, end.y, start.z},
            end};
}

/// The ways with one upright piece, the most even first. None if the end isn't far enough to the
/// right.
auto WaysAcross(const WireEnds& wire) -> std::vector<Way>
{
    constexpr int kLanes = 40;
    const float middle = (wire.leaves + wire.arrives) * 0.5f;
    if (wire.arrives < wire.leaves)
        return {};

    std::vector<Way> ways{WayAcrossAt(wire, middle)};
    for (int lane = 1; lane <= kLanes; ++lane)
    {
        const float aside = static_cast<float>(lane) * kBetweenWires;
        if (middle - aside < wire.leaves)
            break;

        ways.push_back(WayAcrossAt(wire, middle - aside));
        ways.push_back(WayAcrossAt(wire, middle + aside));
    }
    return ways;
}

/// The ways that go over or under: halfway between the two ends, then just past each node that
/// could be in the way, the least out of the way first.
auto WaysOver(const WireEnds& wire, const std::vector<Rect>& nodes) -> std::vector<Way>
{
    constexpr float kPastNode = kRoomByNode + kBetweenWires;
    const float left = std::min(wire.leaves, wire.arrives);
    const float right = std::max(wire.leaves, wire.arrives);
    const float halfway = (wire.start.y + wire.end.y) * 0.5f;

    std::vector<float> heights{halfway};
    for (const Rect& node : nodes)
    {
        if (node.right < left || node.left > right)
            continue;

        heights.push_back(node.top + kPastNode);
        heights.push_back(node.bottom - kPastNode);
    }
    std::ranges::sort(heights, {}, [&](float height) { return std::abs(height - halfway); });

    std::vector<Way> ways;
    for (const float height : heights)
        for (const float aside : {0.0f, kBetweenWires, -kBetweenWires})
            ways.push_back(WayOverAt(wire, height + aside));
    return ways;
}

/// Whether a way runs over a node, or too close by. It may touch the two it joins where it leaves
/// and arrives, however they're turned.
auto CrossesNode(const Way& way, const WireEnds& wire, const std::vector<Rect>& nodes) -> bool
{
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const Rect piece = CoverOf(way[i - 1], way[i]);
        const int leaves = i == 1 ? wire.from : -1;
        const int arrives = i + 1 == way.size() ? wire.to : -1;
        for (int place = 0; place < static_cast<int>(nodes.size()); ++place)
        {
            if (place == leaves || place == arrives)
                continue;

            const bool isItsOwn = place == wire.from || place == wire.to;
            const Rect& node = nodes[static_cast<std::size_t>(place)];
            if (Overlap(piece, node, isItsOwn ? 0.0f : kRoomByNode))
                return true;
        }
    }
    return false;
}

/// Whether two ways run side by side, too close to tell apart, anywhere. Crossing is fine.
auto RunsAlong(const Way& way, const Way& other) -> bool
{
    constexpr float kTooClose = kBetweenWires * 0.75f;
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const bool isUpright = i % 2 == 0;
        const Rect piece = CoverOf(way[i - 1], way[i]);
        for (std::size_t j = 1; j < other.size(); ++j)
        {
            const bool isOtherUpright = j % 2 == 0;
            if (isUpright == isOtherUpright &&
                Overlap(piece, CoverOf(other[j - 1], other[j]), kTooClose))
                return true;
        }
    }
    return false;
}

/// Whether a way for the next wire keeps clear of those already routed.
auto IsClear(const Way& way,
             const WireEnds& wire,
             const std::vector<WireEnds>& wires,
             const std::vector<Way>& routed) -> bool
{
    for (std::size_t i = 0; i < routed.size(); ++i)
    {
        // Wires out of one pin may share a way, up to where they part.
        const bool isFromOnePin = wires[i].from == wire.from && wires[i].start.y == wire.start.y;
        if (!isFromOnePin && RunsAlong(way, routed[i]))
            return false;
    }
    return true;
}

constexpr float kBehindFace = 3.0f; // how far a pin's middle is behind the side in view

/// The wire with both ends the same depth, for a way that's flat. Ends that differ belong to a node
/// turned by hand: the wire keeps to where unturned nodes' pins are, and only its last piece
/// reaches for the pin.
auto Flattened(WireEnds wire) -> WireEnds
{
    const bool isFlat = std::abs(wire.start.z - wire.end.z) < 0.5f;
    if (!isFlat)
        wire.start.z = wire.end.z = kHalfThickness - kBehindFace;
    return wire;
}

} // namespace

auto PinPlace(const Node& node, Vec3 pin, bool isInput, bool isSquare) -> Vec3
{
    const float front = node.half.z - kBehindFace;
    if (node.side == Side::Front)
        return isSquare ? Vec3{pin.x, pin.y, front} : pin;
    if (node.side == Side::Back)
        return {pin.x, pin.y, front}; // so its wire runs behind the node, not over the name on it

    // By the edge its wire comes to, and near the side in view even if it's one from the far side.
    const bool isInView = isInput == (node.side == Side::Inputs);
    const float near = node.half.x - kBehindFace;
    return {node.side == Side::Inputs ? -near : near, pin.y, isInView ? -node.half.z : node.half.z};
}

auto CoverOf(const Node& node) -> Rect
{
    const bool isSideways = node.side == Side::Inputs || node.side == Side::Outputs;
    const float wide = isSideways ? node.half.z : node.half.x;
    const float deep = isSideways ? node.half.x : node.half.z;
    const float half = wide * std::abs(std::cos(node.turn)) + deep * std::abs(std::sin(node.turn));
    return {node.centre.x - half, node.centre.y - node.half.y, node.centre.x + half,
            node.centre.y + node.half.y};
}

auto EndsOf(const Level& level, const Wire& wire, bool isSquare) -> WireEnds
{
    const Node& from = level.nodes[static_cast<std::size_t>(wire.from)];
    const Node& to = level.nodes[static_cast<std::size_t>(wire.to)];
    const Vec3 start = PinPlace(from, OutputPin(from, wire.fromRow), false, isSquare);
    const Vec3 end = PinPlace(to, InputPin(to, wire.toRow), true, isSquare);
    return {.start = PointAt(BodyOnLevel(from), start),
            .end = PointAt(BodyOnLevel(to), end),
            .leaves = CoverOf(from).right + kStub,
            .arrives = CoverOf(to).left - kStub,
            .from = wire.from,
            .to = wire.to};
}

auto RouteWires(const std::vector<WireEnds>& wires, const std::vector<Rect>& nodes)
    -> std::vector<Way>
{
    std::vector<Way> routed;
    for (const WireEnds& whole : wires)
    {
        const WireEnds wire = Flattened(whole);
        std::vector<Way> passable;
        const auto findClear = [&](const std::vector<Way>& ways) -> bool {
            for (const Way& way : ways)
            {
                if (CrossesNode(way, wire, nodes))
                    continue;
                if (IsClear(way, wire, wires, routed))
                {
                    passable = {way};
                    return true;
                }
                passable.push_back(way);
            }
            return false;
        };

        const std::vector<Way> across = WaysAcross(wire);
        if (!findClear(across) && !findClear(WaysOver(wire, nodes)) && passable.empty())
            passable.push_back(across.empty() ? WaysOver(wire, {}).front() : across.front());
        routed.push_back(passable.front());
    }

    for (std::size_t i = 0; i < wires.size(); ++i)
    {
        routed[i].front() = wires[i].start;
        routed[i].back() = wires[i].end;
    }
    return routed;
}

auto PlaceAlong(const Way& way, float share) -> Vec3
{
    float whole = 0.0f;
    for (std::size_t i = 1; i < way.size(); ++i)
        whole += Length(way[i] - way[i - 1]);

    float left = std::clamp(share, 0.0f, 1.0f) * whole;
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const Vec3 step = way[i] - way[i - 1];
        const float length = Length(step);
        if (left <= length && length > 0.0f)
            return way[i - 1] + step * (left / length);

        left -= length;
    }
    return way.back();
}

} // namespace gv::prototype

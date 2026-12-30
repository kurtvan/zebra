// Right-angled wires. See Route.hpp.

#include "graphview/Route.hpp"

#include <algorithm>
#include <cstddef>

namespace gv::graphview {

namespace {

constexpr float kStub = 26.0f;       // how far from a node a wire may turn: a little past its pins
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

/// Out, up or down to `height`, across there, and in to the end. `further`: how far beyond the
/// nearest it could turn, at both ends.
auto WayOverAt(const WireEnds& wire, float height, float further) -> Way
{
    const Vec3 start = wire.start;
    const Vec3 end = wire.end;
    const float leaves = wire.leaves + (wire.leavesLeft ? -further : further);
    const float arrives = wire.arrives + (wire.arrivesFromRight ? further : -further);
    return {start,
            {leaves, start.y, start.z},
            {leaves, height, start.z},
            {arrives, height, start.z},
            {arrives, end.y, start.z},
            end};
}

/// Whether a wire can turn up or down here, having gone straight out of one pin, and still go
/// straight into the other.
auto CanTurnAt(const WireEnds& wire, float across) -> bool
{
    const bool isPastStart = wire.leavesLeft ? across <= wire.leaves : across >= wire.leaves;
    const bool isBeforeEnd =
        wire.arrivesFromRight ? across >= wire.arrives : across <= wire.arrives;
    return isPastStart && isBeforeEnd;
}

/// The ways with one upright piece, the most even first. None if there's no room for one.
auto WaysAcross(const WireEnds& wire) -> std::vector<Way>
{
    constexpr int kLanes = 40;
    float middle = (wire.leaves + wire.arrives) * 0.5f;
    if (wire.leavesLeft != wire.arrivesFromRight) // both ends open to the same side
        middle = wire.leavesLeft ? std::min(wire.leaves, wire.arrives)
                                 : std::max(wire.leaves, wire.arrives);
    if (!CanTurnAt(wire, middle))
        return {};

    std::vector<Way> ways{WayAcrossAt(wire, middle)};
    for (int lane = 1; lane <= kLanes; ++lane)
    {
        const float aside = static_cast<float>(lane) * kBetweenWires;
        for (const float across : {middle - aside, middle + aside})
        {
            if (CanTurnAt(wire, across))
                ways.push_back(WayAcrossAt(wire, across));
        }
    }
    return ways;
}

/// A height a wire could go across at, and which way is away from what it passes.
struct Crossing {
    float height{0.0f}, away{0.0f};
};

/// The ways that go over or under: halfway between the two ends, then just past each node that
/// could be in the way, the least out of the way first. Each has a few lanes, one round the other,
/// for wires going the same way.
auto WaysOver(const WireEnds& wire, const std::vector<Rect>& nodes) -> std::vector<Way>
{
    constexpr float kPastNode = kRoomByNode + kBetweenWires;
    constexpr int kLanes = 6;
    const float left = std::min(wire.leaves, wire.arrives);
    const float right = std::max(wire.leaves, wire.arrives);
    const float halfway = (wire.start.y + wire.end.y) * 0.5f;

    std::vector<Crossing> crossings{{halfway, 1.0f}, {halfway, -1.0f}};
    for (const Rect& node : nodes)
    {
        if (node.right < left || node.left > right)
            continue;

        crossings.push_back({node.top + kPastNode, 1.0f});
        crossings.push_back({node.bottom - kPastNode, -1.0f});
    }
    std::ranges::sort(crossings, {}, [&](const Crossing& crossing) {
        return std::abs(crossing.height - halfway);
    });

    std::vector<Way> ways;
    for (const Crossing& crossing : crossings)
        for (int lane = 0; lane < kLanes; ++lane)
        {
            const float further = static_cast<float>(lane) * kBetweenWires;
            ways.push_back(WayOverAt(wire, crossing.height + crossing.away * further, further));
        }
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

} // namespace

auto EndsOf(const SeenLevel& seen, const Wire& wire, const std::vector<Rect>& covers) -> WireEnds
{
    const Vec3 start = EndOf(seen, {wire.from, wire.fromRow, false});
    const Vec3 end = EndOf(seen, {wire.to, wire.toRow, true});
    const Rect& from = covers[static_cast<std::size_t>(wire.from)];
    const Rect& to = covers[static_cast<std::size_t>(wire.to)];
    const bool leavesLeft = IsBackwards(seen, wire.from);
    const bool arrivesFromRight = IsBackwards(seen, wire.to);
    return {.start = AtHeight(start, seen.toward, kWirePlane),
            .end = AtHeight(end, seen.toward, kWirePlane),
            .leaves = leavesLeft ? from.left - kStub : from.right + kStub,
            .arrives = arrivesFromRight ? to.right + kStub : to.left - kStub,
            .leavesLeft = leavesLeft,
            .arrivesFromRight = arrivesFromRight,
            .from = wire.from,
            .to = wire.to,
            .startHeight = start.z,
            .endHeight = end.z};
}

auto RouteWires(const std::vector<WireEnds>& wires, const std::vector<Rect>& nodes)
    -> std::vector<Way>
{
    std::vector<Way> routed;
    for (const WireEnds& wire : wires)
    {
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
    return routed;
}

auto PiecesOf(const Way& way, const WireEnds& wire, Vec3 toward) -> std::vector<Piece>
{
    const auto heightOf = [&](std::size_t piece) {
        if (piece == 1)
            return wire.startHeight;
        return piece + 1 == way.size() ? wire.endHeight : kWirePlane;
    };

    std::vector<Piece> pieces;
    for (std::size_t i = 1; i < way.size(); ++i)
    {
        const float height = heightOf(i);
        pieces.push_back({AtHeight(way[i - 1], toward, height), AtHeight(way[i], toward, height)});
    }
    return pieces;
}

auto DashesOf(const std::vector<Piece>& pieces) -> std::vector<Piece>
{
    constexpr float kDash = 12.0f;
    constexpr float kGap = 12.0f;
    std::vector<Piece> dashes;
    for (const Piece& piece : pieces)
    {
        const Vec3 whole = piece.to - piece.from;
        const float length = Length(whole);
        for (float at = 0.0f; at < length; at += kDash + kGap)
        {
            const float end = std::min(at + kDash, length);
            dashes.push_back(
                {piece.from + whole * (at / length), piece.from + whole * (end / length)});
        }
    }
    return dashes;
}

auto PlaceAlong(const std::vector<Piece>& pieces, float share) -> Vec3
{
    float whole = 0.0f;
    for (const Piece& piece : pieces)
        whole += Length(piece.to - piece.from);

    float left = std::clamp(share, 0.0f, 1.0f) * whole;
    for (const Piece& piece : pieces)
    {
        const float length = Length(piece.to - piece.from);
        if (left <= length && length > 0.0f)
            return piece.from + (piece.to - piece.from) * (left / length);

        left -= length;
    }
    return pieces.back().to;
}

} // namespace gv::graphview

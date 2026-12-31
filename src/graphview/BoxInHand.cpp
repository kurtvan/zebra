// What a dragged box takes. See BoxInHand.hpp.

#include "graphview/BoxInHand.hpp"

#include "graphview/WireInHand.hpp"

#include <algorithm>

namespace gv::graphview {

namespace {

auto DoTouch(const Rect& one, const Rect& other) -> bool
{
    return one.left <= other.right && one.right >= other.left && one.bottom <= other.top &&
           one.top >= other.bottom;
}

} // namespace

auto RectOf(const BoxInHand& box) -> Rect
{
    const auto [left, right] = std::minmax(box.from.x, box.to.x);
    const auto [bottom, top] = std::minmax(box.from.y, box.to.y);
    return {left, bottom, right, top};
}

auto NodesTouched(const SeenLevel& seen, const Rect& onLevel) -> std::vector<int>
{
    std::vector<int> touched;
    for (int node = 0; node < static_cast<int>(seen.level.nodes.size()); ++node)
    {
        const bool isEdge = IsGroupEdge(seen.level.nodes[static_cast<std::size_t>(node)]);
        if (!isEdge && DoTouch(OutlineOf(seen, node), onLevel))
            touched.push_back(node);
    }
    return touched;
}

auto TakenBy(const BoxInHand& box,
             const Graph& graph,
             const SeenLevel& seen,
             const WireRoutes& routes,
             const Picks& picked) -> Picks
{
    const Rect onLevel = RectOf(box);
    const Picks kept = box.isAdding ? picked : Picks{};
    Picks touched;

    if (!box.isForWires)
    {
        for (const int node : NodesTouched(seen, onLevel))
            touched.nodes.push_back({box.level, node});
    }

    const bool takesWires = box.isForWires || (touched.nodes.empty() && kept.nodes.empty());
    if (takesWires)
    {
        for (const int place : WiresThrough(routes, onLevel))
        {
            const Wire& wire = seen.level.wires[static_cast<std::size_t>(place)];
            touched.wires.push_back(NameOf(graph, box.level, Pin{wire.to, wire.toRow, true}));
        }
    }
    return Joined(graph, kept, touched);
}

auto FindAgain(const Graph& was, const BoxInHand& box, const Graph& now) -> std::optional<BoxInHand>
{
    const int level = FindLevelAgain(was, box.level, now);
    if (level < 0)
        return std::nullopt;

    BoxInHand found = box;
    found.level = level;
    found.taken = FindAgain(was, box.taken, now);
    return found;
}

} // namespace gv::graphview

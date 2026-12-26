#pragma once

// The geometry of dropping a node on a wire: which drawn wires pass through the node's box, and the
// routes of the wires while a node is carried over them. Pure, for app/GraphEditorInsert.cpp.

#include "app/WireRoute.hpp"

#include <algorithm>
#include <cstddef>
#include <utility>
#include <vector>

namespace gv::app {

/// Whether the right-angle polyline `line` passes through `box`.
inline auto PassesThrough(const std::vector<ImVec2>& line, const WireBox& box) -> bool
{
    for (size_t i = 0; i + 1 < line.size(); ++i)
    {
        const ImVec2 a = line[i];
        const ImVec2 b = line[i + 1];

        // A run is level or upright, so it's in the box if its extent overlaps it on both axes.
        const bool acrossX = std::max(a.x, b.x) >= box.min.x && std::min(a.x, b.x) <= box.max.x;
        const bool acrossY = std::max(a.y, b.y) >= box.min.y && std::min(a.y, b.y) <= box.max.y;

        if (acrossX && acrossY)
            return true;
    }
    return false;
}

/// The indices of the `lines` a node in `box` could be wired into: those passing through it, the one
/// nearest its middle first. None when the node is only being moved (Cmd held).
inline auto WiresToTry(const WireBox& box,
                       const std::vector<std::vector<ImVec2>>& lines,
                       bool justMoving) -> std::vector<size_t>
{
    if (justMoving)
        return {};

    const ImVec2 middle((box.min.x + box.max.x) * 0.5f, (box.min.y + box.max.y) * 0.5f);
    std::vector<std::pair<float, size_t>> found;

    for (size_t i = 0; i < lines.size(); ++i)
    {
        if (PassesThrough(lines[i], box))
            found.emplace_back(DistanceToPolyline(middle, lines[i]), i);
    }
    std::ranges::sort(found);

    std::vector<size_t> indices;

    for (const auto& [distance, index] : found)
        indices.push_back(index);

    return indices;
}

/// The index `box` has once box `removed` is taken out of the list: -1 for that one itself.
inline auto IndexWithout(int box, int removed) -> int
{
    if (box == removed)
        return -1;

    return box > removed ? box - 1 : box;
}

/// RouteWires, but the other wires run as if box `carried` weren't there, so they stay put under the
/// node being carried over them. Its own wires still go round it. -1: nothing is carried.
inline auto RouteUnderCarried(const std::vector<WireBox>& boxes,
                              const std::vector<WireEnds>& ends,
                              int carried) -> std::vector<std::vector<ImVec2>>
{
    if (carried < 0)
        return RouteWires(boxes, ends);

    std::vector<WireBox> others = boxes;
    others.erase(others.begin() + carried);

    std::vector<WireEnds> moved = ends;
    std::vector<WireEnds> own; //!< Routed again on their own, round every box.
    std::vector<size_t> ownAt;

    for (size_t i = 0; i < moved.size(); ++i)
    {
        WireEnds& wire = moved[i];

        if (wire.fromBox == carried || wire.toBox == carried)
        {
            own.push_back(wire);
            ownAt.push_back(i);
        }
        wire.fromBox = IndexWithout(wire.fromBox, carried);
        wire.toBox = IndexWithout(wire.toBox, carried);
    }
    auto lines = RouteWires(others, moved);

    if (own.empty())
        return lines;

    auto whole = RouteWires(boxes, own);

    for (size_t i = 0; i < own.size(); ++i)
        lines[ownAt[i]] = std::move(whole[i]);

    return lines;
}

} // namespace gv::app

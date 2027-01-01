#pragma once

// The ground round the nodes of a level, where a new one can go: which place of the show the
// pointer is on, and how far from there it's clear of the others. Pure.

#include "graphview/LayOut.hpp"
#include "graphview/Places.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

/// Where a node would be put.
struct GroundPlace {
    std::vector<std::string> path{}; //!< BlockLevel::path: the groups it's in, outermost first.
    CanvasPlace at{};                //!< Its top left corner.
};

/// The place of `level` along `sight`, on a whole point.
auto GroundUnder(const Graph& graph, const PlacedLevel& level, const Ray& sight) -> GroundPlace;

/// What a node covers of its level.
auto BoundsOf(const Node& node) -> Rect;

/// The shortest way to move all of `wanted` by to have none of them on or right beside `taken`.
auto WayToClear(const std::vector<Rect>& wanted, const std::vector<Rect>& taken) -> Vec3;

} // namespace gv::graphview

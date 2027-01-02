#pragma once

// A level as it's seen just now, on the flat plane its wires run in. A turned node's pins
// are nearer or further than it, so wires and name tags go by where they look to be on it: then
// they stay at right angles, and meet, from wherever they're looked at. Pure.

#include "graphview/Places.hpp"
#include "graphview/Wiring.hpp"

#include <string>
#include <vector>

namespace gv::graphview {

/// How near the viewer unturned nodes' pins are, so there everything is just where it looks to be.
inline constexpr float kWirePlane = 0.0f;

struct SeenLevel {
    const Level& level;
    const PlacedLevel& placed;
    Vec3 toward{}; //!< The way to the viewer. Everything here is in the level's own units.
};

auto SeeLevel(const Graph& graph, const PlacedLevel& placed, const View& view) -> SeenLevel;

/// The point at height `z` that looks to be where `point` is, with the viewer that way.
auto AtHeight(Vec3 point, Vec3 toward, float z) -> Vec3;

/// A pin's middle, where it really is.
auto PlaceOf(const SeenLevel& seen, const Pin& pin) -> Vec3;
/// Its outer end, where its wire leaves.
auto EndOf(const SeenLevel& seen, const Pin& pin) -> Vec3;
/// Whether a node is turned past its side, so its inputs are on the right.
auto IsBackwards(const SeenLevel& seen, int node) -> bool;

/// What a node covers of the plane.
auto OutlineOf(const SeenLevel& seen, int node) -> Rect;

inline constexpr float kTagSize = 14.0f;
inline constexpr float kTagPadding = 6.0f;

/// A pin's name and kind beside its node, on the side it sticks out to, for a side too thin to
/// write on.
struct Tag {
    Pin pin{};
    std::string name;
    Rect box{};
};

/// Whether a node is turned so that a side faces the viewer more than its front or back does.
auto ShowsSide(const SeenLevel& seen, int node) -> bool;
/// The names of the pins on that side. None if it isn't shown.
auto TagsOf(const SeenLevel& seen, int node) -> std::vector<Tag>;

/// The node's own name, over it.
auto TitleTagOf(const SeenLevel& seen, int node) -> Tag;

/// What wires have to go round: the node with its tags.
auto CoverOf(const SeenLevel& seen, int node) -> Rect;

} // namespace gv::graphview

#pragma once

// Where every node is in the world, for the levels that can be seen: a group's inside sits in a
// hollow in the group itself, so getting closer to a group is all it takes to go into it. Pure.

#include "graphview/Face.hpp"
#include "graphview/Graph.hpp"
#include "graphview/View.hpp"
#include "graphview/Wishes.hpp"

#include <vector>

namespace gv::graphview {

/// How far behind a level's nodes the back wall of its hollow is: clear of any node turned
/// sideways. Shadows fall nearer, as in the scene, which has no wall (Solids.cpp).
inline constexpr float kWallBehind = 200.0f;

/// How squarely a side has to face the viewer to be worked with: 1 straight on, 0 edge-on.
inline constexpr float kFacesEnough = 0.4f;
/// Less than this and nothing on it can be seen.
inline constexpr float kEdgeOn = 0.02f;

struct PlacedNode {
    int node{0};
    Mat4 body{};      //!< From the node's own units to the world.
    float open{0.0f}; //!< A group: 0 closed, 1 wide open.

    // How squarely sides face the viewer: 1 straight on, below 0 away. Minus that is the side
    // opposite's.
    float front{1.0f}, left{0.0f};
};

/// How strongly what's on a node's front shows, 0..1: a group's goes before it opens.
auto FaceStrength(const PlacedNode& placed) -> float;
/// Whether its sliders can be slid: there to see, and not nearly edge-on.
auto CanSlide(const PlacedNode& placed) -> bool;
/// The same for its pins, which stick out of the side: they're hidden once that's turned away.
auto CanWire(const PlacedNode& placed, bool isInput) -> bool;

struct PlacedLevel {
    int level{0};
    Mat4 frame{};      //!< From the level's own units to the world.
    float shown{1.0f}; //!< How open the group round it is. The scene: 1.
    std::vector<PlacedNode> nodes{};
};

/// So small on the screen that it's only its block, with no pins to see or take.
auto IsTiny(const Node& node, float pixelsPerUnit) -> bool;
/// Whether what's written on it can be read. If not, its words, rows and marks aren't there: not to
/// see, and not to press.
auto IsReadable(float pixelsPerUnit) -> bool;
/// Whether it's too small for what's on its screen. A picture shows for longer than words can be
/// read: from afar it's what tells the nodes apart.
auto IsScreenTiny(const Node& node, Screen shown, float pixelsPerUnit) -> bool;

/// Where a node is on its own level: from its units to the level's.
auto BodyOnLevel(const Node& node) -> Mat4;

/// What all of a level's nodes cover. Without nodes: nothing, in the middle.
auto BoundsOf(const Level& level) -> Rect;

/// The scene, then the inside of each group that's open at all, outermost first.
auto PlaceNodes(const Graph& graph, const View& view) -> std::vector<PlacedLevel>;

/// The innermost level that's more open than not: the one being worked in.
auto LevelInHand(const std::vector<PlacedLevel>& placed) -> const PlacedLevel&;

/// How far back the view should rest: on the level being worked in, and part of the way there while
/// a group opens, so nothing jumps.
auto DepthInHand(const std::vector<PlacedLevel>& placed) -> float;

/// One node, on whichever level.
struct Picked {
    int level{-1}, node{-1};

    auto operator==(const Picked&) const -> bool = default;
};

/// The frame a level has with every group facing the viewer and still.
auto SettledFrame(const Graph& graph, int level) -> Mat4;

/// Where to look from to see all of `level`.
auto LookAtLevel(const Graph& graph, const View& view, int level) -> Look;

/// Where to look from to have a node in the middle: from as near as now, but for one that's too big
/// for that, and from no further than all of its level needs. A group stays closed.
auto LookAtNode(const Graph& graph, const View& view, const Picked& picked) -> Look;

/// Where to look from to have `part` of a level fill the window, with some room round it. A group
/// on it stays closed.
auto LookAtPart(const Graph& graph, const View& view, int level, const Rect& part) -> Look;

/// Where `was`'s level or node is in `now`, another frame's graph: the one with its ids, in the
/// groups with theirs. -1: it's gone.
auto FindLevelAgain(const Graph& was, int level, const Graph& now) -> int;
auto FindAgain(const Graph& was, const Picked& picked, const Graph& now) -> Picked;

/// The node with this name. Node -1: there's none.
auto FindNode(const Graph& graph, const NodeName& name) -> Picked;

/// What a wish calls it. The nodes at a group's edge, inside, stand for the group itself.
auto NameOf(const Graph& graph, const Picked& picked) -> NodeName;

struct Hit {
    int node{-1};  //!< -1: nothing.
    Vec3 onFace{}; //!< Where on it, in the node's own units.

    /// Whether it's on `node`'s front, not a side or the back.
    auto IsOnFront(const Node& hit) const -> bool
    {
        return onFace.z > hit.half.z - 0.5f;
    }
};

/// The nearest node of `level` along `sight`.
auto NodeUnder(const Graph& graph, const PlacedLevel& level, const Ray& sight) -> Hit;

} // namespace gv::graphview

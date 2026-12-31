#pragma once

// Which nodes' fronts can be worked with as flat pieces of the window, for the app to draw its own
// controls on, and where in the window those go. Pure.

#include "graphview/Places.hpp"

#include <vector>

namespace gv::graphview {

/// A node as it lies in the window. Places are in points, from the window's bottom left.
struct Front {
    int node{0};
    Rect box{};        //!< All that can be seen of it.
    float scale{0.0f}; //!< Points in one of the node's own units.
    bool isStraight{false}; //!< It faces the viewer straight on.
    /// It's straight, nothing is over it, and what's on it can be read.
    bool isClear{false};
};

/// Every node of `level`, in its order, in a window this big.
auto FrontsOf(const Graph& graph,
              const PlacedLevel& level,
              const View& view,
              float windowWidth,
              float windowHeight) -> std::vector<Front>;

/// Where the control on `row` goes, on `front` of its node.
auto ControlBoxIn(const Front& front, const Node& node, int row) -> Rect;

auto Overlap(const Rect& one, const Rect& other) -> bool;
/// The smallest box with both in it.
auto Around(const Rect& one, const Rect& other) -> Rect;

/// Whether `box` is where the trail is, or the button that turns every node.
auto IsUnderSigns(const Graph& graph,
                  int level,
                  float windowWidth,
                  float windowHeight,
                  const Rect& box) -> bool;

} // namespace gv::graphview

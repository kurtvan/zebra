#pragma once

// The blocks that make up one node: the black one that its picture covers, a second border when
// it's selected, and the pages behind a group.

#include "graphview/Places.hpp"
#include "graphview/draw/Solids.hpp"

#include <vector>

namespace gv::graphview {

/// How much of its front a group has lost: none until what's on it is fading, then quickly, so the
/// front is never left blank.
auto HoleOf(const PlacedNode& placed) -> float;

/// As big as the node's face. From the side it's as tall as all that hangs under it too: the pins
/// are on it.
auto BlockOf(const Node& node, const PlacedNode& placed) -> Solid;

/// Adds the strips round and behind the side of `block` that faces the viewer, each as many
/// `pixels` wide as it looks from anywhere. What belongs together has one number, counted on from
/// `numbered`.
void AddBorder(const Solid& block,
               const PlacedNode& placed,
               float pixel,
               int& numbered,
               std::vector<Solid>& blocks);
void AddPages(const Solid& block,
              const PlacedNode& placed,
              float pixel,
              int& numbered,
              std::vector<Solid>& blocks);

} // namespace gv::graphview

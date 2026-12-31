#pragma once

// From a scene's blocks to the graph that's drawn and handled: every block a node of the size its
// rows need, where the show has it, and every wire between two of their pins. Made again for every
// frame: SceneBlocks is the truth, and Graph how that looks. Pure.

#include "graphview/Graph.hpp"
#include "graphview/SceneBlocks.hpp"

namespace gv::graphview {

/// How many of the graph's units one of the show's is (Block::x). Blocks are bigger than nodes on
/// today's canvas, so they're this much further apart, or they'd overlap.
inline constexpr float kUnitsPerCanvasPoint = 1.8f;

/// A place in the show's own units (Block::x and y): `y` grows downwards.
struct CanvasPlace {
    float x{0.0f}, y{0.0f};
};

/// Where that is on its level, and back: the one place that knows how the two go together.
auto OnLevel(CanvasPlace place) -> Vec3;
auto OnCanvas(Vec3 onLevel) -> CanvasPlace;

auto LayOut(SceneBlocks scene) -> Graph;

} // namespace gv::graphview

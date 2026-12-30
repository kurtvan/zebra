#pragma once

// Describes the scene being edited as blocks for the 3D node graph to draw
// (graphview/SceneBlocks.hpp): what today's canvas shows on its nodes. What's inside
// its groups isn't read yet.

#include "app/nodes/NodeUi.hpp"
#include "graphview/SceneBlocks.hpp"

namespace gv::app {

/// The scene of `app` now, with every setting where its wire has it this frame. It changes nothing.
/// It's cheap enough to call every frame (test_scene_blocks.cpp measures it).
auto ReadSceneBlocks(NodeContext& app) -> graphview::SceneBlocks;

} // namespace gv::app

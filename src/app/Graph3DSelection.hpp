#pragma once

// What's done with all that's selected in the 3D graph: deleting, duplicating, grouping,
// ungrouping, arranging, folding up and switching previews, each one undo step. The edits are the
// 2D graph's own (Deleting.hpp, SelectionEdits.hpp), here also on the level inside a group.
// Graph3DEdits.cpp calls it.

#include "app/ReadSceneBlocks.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Wishes.hpp"

#include <vector>

namespace gv::app {

/// What can be done with `picked`, for the bar beside it. Its own act doesn't matter.
auto WhatFits(const graphview::PickedWish& picked, const model::Graph& scene)
    -> std::vector<graphview::PickedAct>;

/// Does what `wish` says to the scene of `app`, or says why not. Deleting leaves what has to stay,
/// and says so. Arranging measures the blocks as `screens` says. Returns the nodes that it made,
/// which are to be selected now.
auto EditSelection(const graphview::PickedWish& wish, NodeContext& app, const BlockScreens& screens)
    -> std::vector<graphview::NodeName>;

} // namespace gv::app

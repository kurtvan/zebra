#pragma once

// What's done with all that's selected in the 3D graph: deleting, duplicating, grouping and
// ungrouping, each one undo step. The edits are the 2D graph's own (Deleting.hpp,
// SelectionEdits.hpp), here also on the level inside a group. Graph3DEdits.cpp calls it.

#include "app/nodes/NodeUi.hpp"
#include "graphview/Wishes.hpp"

#include <vector>

namespace gv::app {

/// Does what `wish` says to the scene of `app`, or says why not. Deleting leaves what has to stay,
/// and says so. Returns the nodes that it made, which are to be selected now.
auto EditSelection(const graphview::PickedWish& wish, NodeContext& app)
    -> std::vector<graphview::NodeName>;

} // namespace gv::app

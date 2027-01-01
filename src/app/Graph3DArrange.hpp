#pragma once

// Arrange in the 3D graph: tidies the selected nodes along their wires, or a whole level's, as one
// undo step. model/Arrange.hpp has the layout, which is the 2D graph's too. Both graphs show a node
// at the same place, so each gets the room that the bigger of the two needs.

#include "app/ReadSceneBlocks.hpp"
#include "model/Arrange.hpp"

#include <map>
#include <string>
#include <vector>

namespace gv::app {

/// Which nodes to arrange. Those of the level that aren't among them stay where they are.
struct ToArrange {
    std::vector<std::string> path{}; //!< The groups round their level, outermost first.
    std::vector<std::string> nodes{};
};

using NodeSizes = std::map<std::string, model::ArrangeSize>;

/// The room each node of the level needs for its block and for its node in the 2D graph, in the
/// show's units. Only inside a window: Dear ImGui measures them.
auto MeasureForBoth(const std::vector<std::string>& path,
                    NodeContext& app,
                    const BlockScreens& screens) -> NodeSizes;

/// Where they go: their top left stays, but they all move aside if they'd be on one that stays.
auto PlaceArranged(const model::Graph& level,
                   const std::vector<std::string>& nodes,
                   const NodeSizes& sizes) -> std::map<std::string, model::Vec2>;

/// Does it. If they're all in place already, there's no undo step.
void Arrange(const ToArrange& what, NodeContext& app, const BlockScreens& screens);

} // namespace gv::app

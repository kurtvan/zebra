#pragma once

// A node carried over the wires of the 3D graph, dragged there or coming from the Library: the wire
// it would go on lights up, by the 2D graph's rules (model/WireInsert.hpp). The edit is made by
// whoever moves or adds the node.

#include "app/NodeMoves.hpp"
#include "app/nodes/NodeUi.hpp"
#include "graphview/Hands.hpp"

#include <map>
#include <optional>
#include <string>
#include <vector>

namespace gv::app {

/// Where a node goes on a wire, both in the group with this path.
struct WiredInAt {
    std::vector<std::string> path{};
    WiredIn on{};
};

struct NodeOverWires {
    graphview::NodeName name{};
    graphview::Rect box{}; //!< What it covers of the level being worked in.
    bool isNew{false};     //!< It comes from the Library, and isn't in the show yet.
};

class Graph3DWireDrops
{
public:
    /// The wire `node` would go on if it were let go now, which lights up with its two pins, and a
    /// tip says so. `scene` has the node in it. Nullopt: there's none, or Cmd is held.
    auto Find(graphview::Hands& hands,
              const NodeOverWires& node,
              const model::Graph& scene,
              NodeContext& app) -> std::optional<WiredInAt>;
    /// The same for the node that's being dragged, if one is.
    auto FindForCarried(graphview::Hands& hands, NodeContext& app) -> std::optional<WiredInAt>;

private:
    auto PinsOn(const model::Wire& wire, const graphview::NodeName& node, const model::Graph& scene)
        -> std::optional<model::Insertion>;

    // What was tried, for as long as it's the same node in the same scene.
    graphview::NodeName m_node{};
    model::Graph m_scene{};
    std::map<std::string, std::optional<model::Insertion>> m_tried{}; //!< By the pin it goes into.
};

} // namespace gv::app

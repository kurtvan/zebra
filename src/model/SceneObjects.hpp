#pragma once

// Which 3D objects reach a Camera, through the nodes that hand objects on (a Transform). The
// Camera's canvas notes count with it, and scene3d/Scene3d.cpp walks the same wires.

#include "model/Graph.hpp"

#include <vector>

namespace gv::model {

/// True if `node` hands on the 3D objects wired into it (a Transform), so it's none itself.
auto HandsOnObjects(const Node& node) -> bool;

/// The nodes wired into `node`'s 3D object inputs, in input order; free inputs are left out.
auto WiredObjects(const Graph& graph, const Node& node) -> std::vector<const Node*>;

/// What reaches a node's 3D object inputs.
struct ObjectCount {
    int drawn{0};
    int lights{0}; //!< The ones that glow (NodeDef::glows).

    auto operator==(const ObjectCount&) const -> bool = default;
};
auto CountObjects(const Graph& graph, const Node& node) -> ObjectCount;

} // namespace gv::model

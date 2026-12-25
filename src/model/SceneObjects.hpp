#pragma once

// Which 3D objects reach a Camera, through the nodes that hand objects on (Transform, Join objects,
// Material). The Camera's rules and its canvas notes count with it, and scene3d/Scene3d.cpp walks the
// same wires.

#include "model/Graph.hpp"

#include <vector>

namespace gv::model {

/// The 3D objects one Camera takes in all, lights among them; one that reaches it by two ways counts twice.
constexpr int kMaxSeenObjects = 1000;

/// True if `node` hands on the 3D objects wired into it (a Transform, a Join objects, a
/// Material), so it's none itself.
auto HandsOnObjects(const Node& node) -> bool;

/// True if `node` is a 3D object whose surface the field wired into it makes (a Field shape, a
/// Field ground).
auto IsMadeByField(const Node& node) -> bool;

/// The nodes wired into `node`'s 3D object inputs, in input order; free inputs are left out.
auto WiredObjects(const Graph& graph, const Node& node) -> std::vector<const Node*>;

/// The 3D objects that reach `node`, straight or through the nodes that hand them on, each once.
auto ObjectsReaching(const Graph& graph, const Node& node) -> std::vector<const Node*>;

/// How many 3D object inputs `node` needs for one free one after the last wired: NodeDef::followWires of
/// the nodes that take any number of objects.
auto ObjectInputsWithOneFree(const Graph& graph, const Node& node) -> int;

/// What reaches a node's 3D object inputs. Each count stops at kMaxSeenObjects + 1.
struct ObjectCount {
    int drawn{0};
    int lights{0};       //!< The ones that glow (NodeDef::glows).
    int madeByFields{0}; //!< Of `drawn`, the ones IsMadeByField, with a field wired in.

    auto operator==(const ObjectCount&) const -> bool = default;
};
auto CountObjects(const Graph& graph, const Node& node) -> ObjectCount;

} // namespace gv::model

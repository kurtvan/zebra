#pragma once

// Each 3D object's triangles. A mesh is built at size one and the vertex shader brings it to its size, so
// only a detail setting (how many triangles) ever rebuilds one. Pure (no GL), so tests check it.

#include "scene3d/Scene3d.hpp"

#include <vector>

namespace gv::scene3d {

constexpr int kVertexFloats = 8; //!< A mesh vertex: position (3), normal (3), UV (2).

/// How big an object's mesh is drawn: a vertex of MeshOf goes, in the object's own space, to
/// position * scale.
struct MeshSize {
    Vec3 scale{1.0f, 1.0f, 1.0f};

    auto operator==(const MeshSize&) const -> bool = default;
};

/// `object`'s size this frame, from its settings: a Box's width, height and depth, a Sphere's radius.
auto MeshSizeOf(const DrawnObject& object) -> MeshSize;

/// What decides `object`'s mesh besides its kind: its detail (a Sphere's), and nothing for a Box.
/// A mesh is rebuilt only when this changes.
auto MeshDetail(const DrawnObject& object) -> int;

/// `object` as triangles at size one (MeshSize), kVertexFloats per vertex, three vertices each,
/// counter-clockwise seen from outside; empty for a kind with no mesh. UVs run 0..1, left to right and
/// bottom to top seen from outside.
auto MeshOf(const DrawnObject& object) -> std::vector<float>;

} // namespace gv::scene3d

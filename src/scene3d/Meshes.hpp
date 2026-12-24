#pragma once

// Each 3D object's triangles. A mesh is built at size one and the vertex shader brings it to its size, so
// only a detail setting (how many triangles) ever rebuilds one. Pure (no GL), so tests check it.

#include "scene3d/Scene3d.hpp"

#include <vector>

namespace gv::scene3d {

constexpr int kVertexFloats = 8; //!< A mesh vertex: position (3), normal (3), UV (2).

/// How big an object's mesh is drawn. A vertex of MeshOf goes, in the object's own space, to
/// position * scale + normal * thickness.
struct MeshSize {
    Vec3 scale{1.0f, 1.0f, 1.0f};
    /// A Torus's tube radius: its mesh's positions are the ring inside the tube.
    float thickness{0.0f};

    auto operator==(const MeshSize&) const -> bool = default;
};

/// `object`'s size this frame, from its settings: a Box's width, height and depth, a Sphere's radius.
auto MeshSizeOf(const DrawnObject& object) -> MeshSize;

/// What decides `object`'s mesh besides its kind: its detail (a Sphere's, a Plane's divisions), and nothing
/// for a Box. A mesh is rebuilt only when this changes.
auto MeshDetail(const DrawnObject& object) -> int;

/// `object` as triangles at size one (MeshSize), kVertexFloats per vertex, three vertices each,
/// counter-clockwise seen from outside; empty for a kind with no mesh. UVs run 0..1, left to right and
/// bottom to top seen from outside.
auto MeshOf(const DrawnObject& object) -> std::vector<float>;

/// Whether `object` is a sheet with no inside (a Plane), so its back shows too.
auto ShowsBack(const DrawnObject& object) -> bool;

} // namespace gv::scene3d

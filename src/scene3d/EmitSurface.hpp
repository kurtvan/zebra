#pragma once

// The surface of the 3D objects a Particles node's dots come off: every triangle where it is this
// frame, and points on them, spread evenly by area. Pure (no GL), so tests check it.
// ParticleLedger starts the dots there.

#include "scene3d/Meshes.hpp"
#include "scene3d/Scene3d.hpp"

#include <map>
#include <utility>
#include <vector>

namespace gv::scene3d {

struct SurfacePoint {
    Vec3 position{};
    Vec3 normal{0.0f, 1.0f, 0.0f}; //!< The way out of the surface there, unit length.
};

/// Which point of a surface: three numbers from 0 up to 1. Evenly random ones give points spread
/// evenly over it.
struct SurfacePick {
    float triangle{0.0f}; //!< How far through the whole area.
    float across{0.0f};
    float along{0.0f};
};

class EmitSurface
{
public:
    EmitSurface() = default;
    EmitSurface(const EmitSurface&) = delete; // its parts point into its own meshes
    auto operator=(const EmitSurface&) -> EmitSurface& = delete;

    /// Takes `objects` as they are now, with their sizes and transforms. Those with no triangles
    /// (MeshOf) add nothing. Their triangles are measured again only when a shape, a size or a
    /// place changed since the last call.
    void Follow(const std::vector<DrawnObject>& objects);

    /// In square world units. 0: there's nowhere to start from.
    [[nodiscard]] auto Area() const -> double
    {
        return m_areaUpTo.empty() ? 0.0 : m_areaUpTo.back();
    }

    /// The point at `pick`. Only while Area() is above 0.
    [[nodiscard]] auto PointAt(const SurfacePick& pick) const -> SurfacePoint;

private:
    /// What decides a mesh: its object's kind and detail (MeshDetail).
    using MeshKey = std::pair<model::NodeType, int>;

    /// All of an object that decides where its triangles are.
    struct PlacedMesh {
        MeshKey mesh;
        MeshSize size;
        Matrix transform{kIdentity};

        auto operator==(const PlacedMesh&) const -> bool = default;
    };

    /// One object's triangles, where it is.
    struct Part {
        const std::vector<float>* mesh{nullptr}; //!< In m_meshes, at size one.
        PlacedMesh placed;
        size_t firstTriangle{0}; //!< Its first one's place in m_areaUpTo.
    };

    struct Corner {
        Vec3 position{};
        Vec3 normal{}; //!< In the object's own space.
    };

    static auto PlacedMeshOf(const DrawnObject& object) -> PlacedMesh;
    /// Builds the meshes of `objects` that aren't built yet, and lets go of those not in m_placed.
    void KeepMeshesOf(const std::vector<DrawnObject>& objects);
    void AddPart(const PlacedMesh& placed);
    static auto CornerOf(const Part& part, size_t vertex) -> Corner;

    std::vector<PlacedMesh> m_placed; //!< The objects last followed.
    std::map<MeshKey, std::vector<float>> m_meshes;
    std::vector<Part> m_parts;
    std::vector<double> m_areaUpTo; //!< By triangle: the area of it and all those before it.
};

} // namespace gv::scene3d

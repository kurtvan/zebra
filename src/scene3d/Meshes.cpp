// Builds the Box, Sphere, Plane and Torus meshes (Meshes.hpp) for the Camera's triangles pass.

#include "scene3d/Meshes.hpp"

#include <algorithm>
#include <cmath>
#include <numbers>

namespace gv::scene3d {

namespace {

using model::NodeType;

constexpr float kFullTurn = 2.0f * std::numbers::pi_v<float>;

struct Vertex {
    Vec3 position;
    Vec3 normal;
};

/// A cell's two triangles, as corners across and up it, counter-clockwise. The first has the cell's whole
/// bottom edge, the second its whole top edge.
constexpr int kCellCorners[2][3][2] = {{{0, 0}, {1, 0}, {1, 1}}, {{0, 0}, {1, 1}, {0, 1}}};

/// How a grid's bottom and top edges end.
enum class Edges
{
    Open,
    Points, //!< Each is one point (a Sphere's poles), so the cells there are single triangles.
};

auto Param(const DrawnObject& object, const char* name) -> float
{
    const auto found = object.params.find(name);
    return found != object.params.end() ? found->second : 1.0f;
}

/// Adds a grid of `columns` x `rows` cells to `mesh`, two triangles each. `vertexAt(u, v)`, 0..1 each,
/// gives its surface, with u then v turning counter-clockwise seen from outside.
template<typename VertexAt>
void AddGrid(std::vector<float>& mesh, int columns, int rows, Edges edges, const VertexAt& vertexAt)
{
    const auto addTriangle = [&](int column, int row, const int (&corners)[3][2]) {
        for (const auto& [across, up] : corners)
        {
            // A point is above the middle of its triangle, so a picture there isn't skewed.
            const bool isPoint = edges == Edges::Points && (row + up == 0 || row + up == rows);
            const float along = isPoint ? 0.5f : static_cast<float>(across);
            const float u = (static_cast<float>(column) + along) / static_cast<float>(columns);
            const float v = static_cast<float>(row + up) / static_cast<float>(rows);
            const Vertex vertex = vertexAt(u, v);
            mesh.insert(mesh.end(), vertex.position.begin(), vertex.position.end());
            mesh.insert(mesh.end(), vertex.normal.begin(), vertex.normal.end());
            mesh.insert(mesh.end(), {u, v});
        }
    };
    const auto cells = static_cast<size_t>(columns) * static_cast<size_t>(rows);
    mesh.reserve(mesh.size() + cells * 6 * kVertexFloats);

    for (int row = 0; row < rows; ++row)
    {
        const bool bottomIsPoint = edges == Edges::Points && row == 0;
        const bool topIsPoint = edges == Edges::Points && row == rows - 1;

        for (int column = 0; column < columns; ++column)
        {
            if (!bottomIsPoint)
                addTriangle(column, row, kCellCorners[0]);
            if (!topIsPoint)
                addTriangle(column, row, kCellCorners[1]);
        }
    }
}

/// 1 x 1 x 1, centred on the origin. Each face has the whole of the UVs.
auto BoxMesh() -> std::vector<float>
{
    // Each face: its normal, then two axes along it with u x v = normal.
    struct Face {
        Vec3 normal, u, v;
    };
    constexpr Face kFaces[] = {
        {{1, 0, 0}, {0, 0, -1}, {0, 1, 0}}, {{-1, 0, 0}, {0, 0, 1}, {0, 1, 0}},
        {{0, 1, 0}, {1, 0, 0}, {0, 0, -1}}, {{0, -1, 0}, {1, 0, 0}, {0, 0, 1}},
        {{0, 0, 1}, {1, 0, 0}, {0, 1, 0}},  {{0, 0, -1}, {-1, 0, 0}, {0, 1, 0}},
    };
    std::vector<float> mesh;

    for (const Face& face : kFaces)
    {
        AddGrid(mesh, 1, 1, Edges::Open, [&](float u, float v) {
            Vertex vertex{{}, face.normal};
            for (size_t axis = 0; axis < 3; ++axis)
                vertex.position[axis] = face.normal[axis] * 0.5f + face.u[axis] * (u - 0.5f) +
                                        face.v[axis] * (v - 0.5f);
            return vertex;
        });
    }
    return mesh;
}

/// Radius 1, centred on the origin. The middle of the UVs faces +z, where the default camera is; their
/// left and right edges meet at the back.
auto SphereMesh(int detail) -> std::vector<float>
{
    std::vector<float> mesh;
    const int rings = std::max(detail / 2, 2);

    AddGrid(mesh, detail, rings, Edges::Points, [](float u, float v) {
        const float round = (u - 0.5f) * kFullTurn;
        const float up = (v - 0.5f) * kFullTurn * 0.5f;
        const Vec3 out{std::sin(round) * std::cos(up), std::sin(up),
                       std::cos(round) * std::cos(up)};
        return Vertex{out, out};
    });
    return mesh;
}

/// 1 x 1, lying flat around the origin, its top facing up.
auto PlaneMesh(int divisions) -> std::vector<float>
{
    std::vector<float> mesh;
    AddGrid(mesh, divisions, divisions, Edges::Open, [](float u, float v) {
        return Vertex{{u - 0.5f, 0.0f, 0.5f - v}, {0.0f, 1.0f, 0.0f}};
    });
    return mesh;
}

/// A ring standing up around the origin, facing +z. Its positions are the ring of radius 1 inside the tube
/// and its normals point out of the tube, so MeshSize gives both radii. U runs round the ring, V round the
/// tube; the middle of the UVs is at the front of the ring's lowest part, the right way up.
auto TorusMesh(int detail) -> std::vector<float>
{
    std::vector<float> mesh;
    const int sides = std::max(detail / 2, 3);

    AddGrid(mesh, detail, sides, Edges::Open, [](float u, float v) {
        const float round = (u + 0.25f) * kFullTurn;
        const float tube = (v - 0.25f) * kFullTurn;
        const Vec3 ring{std::cos(round), std::sin(round), 0.0f};
        return Vertex{ring, {ring[0] * std::cos(tube), ring[1] * std::cos(tube), std::sin(tube)}};
    });
    return mesh;
}

} // namespace

auto MeshSizeOf(const DrawnObject& object) -> MeshSize
{
    switch (object.kind)
    {
        case NodeType::Box:
            return {{Param(object, "sizeX"), Param(object, "sizeY"), Param(object, "sizeZ")}};
        case NodeType::Sphere: {
            const float radius = Param(object, "radius");
            return {{radius, radius, radius}};
        }
        case NodeType::Plane:
            return {{Param(object, "sizeX"), 1.0f, Param(object, "sizeZ")}};
        case NodeType::Torus: {
            const float ring = Param(object, "ringRadius");
            return {{ring, ring, ring}, Param(object, "tubeRadius")};
        }
        default:
            return {};
    }
}

auto MeshDetail(const DrawnObject& object) -> int
{
    switch (object.kind)
    {
        case NodeType::Sphere:
        case NodeType::Torus:
            return std::max(static_cast<int>(std::lround(Param(object, "detail"))), 3);
        case NodeType::Plane:
            return std::max(static_cast<int>(std::lround(Param(object, "divisions"))), 1);
        default:
            return 0;
    }
}

auto MeshOf(const DrawnObject& object) -> std::vector<float>
{
    switch (object.kind)
    {
        case NodeType::Box:
            return BoxMesh();
        case NodeType::Sphere:
            return SphereMesh(MeshDetail(object));
        case NodeType::Plane:
            return PlaneMesh(MeshDetail(object));
        case NodeType::Torus:
            return TorusMesh(MeshDetail(object));
        default:
            return {};
    }
}

auto ShowsBack(const DrawnObject& object) -> bool
{
    return object.kind == NodeType::Plane;
}

} // namespace gv::scene3d

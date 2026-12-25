// Points spread evenly over 3D objects' triangles, for particles to start from (EmitSurface.hpp).

#include "scene3d/EmitSurface.hpp"

#include "scene3d/Geometry.hpp"

#include <algorithm>
#include <cmath>
#include <iterator>

namespace gv::scene3d {

namespace {

constexpr size_t kTriangleFloats = 3 * static_cast<size_t>(kVertexFloats);

auto Minus(Vec3 a, Vec3 b) -> Vec3
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

auto Cross(Vec3 a, Vec3 b) -> Vec3
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

auto Dot(Vec3 a, Vec3 b) -> float
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

/// `a`, `b` and `c` mixed by `shares`, which add up to 1.
auto Mix(Vec3 a, Vec3 b, Vec3 c, Vec3 shares) -> Vec3
{
    Vec3 mixed{};
    for (size_t axis = 0; axis < 3; ++axis)
        mixed[axis] = a[axis] * shares[0] + b[axis] * shares[1] + c[axis] * shares[2];
    return mixed;
}

/// `normal` as a surface under `transform` has it: still square to a surface that's stretched, and
/// still outwards from one that's mirrored. Unit length.
auto NormalUnder(const Matrix& transform, Vec3 normal) -> Vec3
{
    const Vec3 x{transform[0], transform[1], transform[2]};
    const Vec3 y{transform[4], transform[5], transform[6]};
    const Vec3 z{transform[8], transform[9], transform[10]};
    const Vec3 yz = Cross(y, z);
    const float outwards = Dot(x, yz) < 0.0f ? -1.0f : 1.0f;

    // The inverse transpose times its determinant, so an object squashed flat has one too.
    const Vec3 turned = Mix(yz, Cross(z, x), Cross(x, y), normal);
    const float length = std::sqrt(Dot(turned, turned));
    if (length <= 0.0f)
        return normal;

    const float scale = outwards / length;
    return {turned[0] * scale, turned[1] * scale, turned[2] * scale};
}

} // namespace

void EmitSurface::Follow(const std::vector<DrawnObject>& objects)
{
    const bool unchanged = std::ranges::equal(objects, m_placed, {}, PlacedMeshOf);
    if (unchanged)
        return;

    m_placed.clear();
    std::ranges::transform(objects, std::back_inserter(m_placed), PlacedMeshOf);
    KeepMeshesOf(objects);

    m_parts.clear();
    m_areaUpTo.clear();

    for (const PlacedMesh& placed : m_placed)
        AddPart(placed);
}

auto EmitSurface::PlacedMeshOf(const DrawnObject& object) -> PlacedMesh
{
    return {{object.kind, MeshDetail(object)}, MeshSizeOf(object), object.transform};
}

void EmitSurface::KeepMeshesOf(const std::vector<DrawnObject>& objects)
{
    std::erase_if(m_meshes, [&](const auto& built) {
        return std::ranges::find(m_placed, built.first, &PlacedMesh::mesh) == m_placed.end();
    });

    for (const DrawnObject& object : objects)
    {
        const MeshKey key{object.kind, MeshDetail(object)};
        if (!m_meshes.contains(key))
            m_meshes[key] = MeshOf(object);
    }
}

void EmitSurface::AddPart(const PlacedMesh& placed)
{
    const std::vector<float>& mesh = m_meshes.at(placed.mesh);
    const Part part{&mesh, placed, m_areaUpTo.size()};
    const size_t triangles = mesh.size() / kTriangleFloats;
    if (triangles == 0)
        return;

    m_parts.push_back(part);

    for (size_t triangle = 0; triangle < triangles; ++triangle)
    {
        const Vec3 a = CornerOf(part, triangle * 3).position;
        const Vec3 b = CornerOf(part, triangle * 3 + 1).position;
        const Vec3 c = CornerOf(part, triangle * 3 + 2).position;
        const Vec3 square = Cross(Minus(b, a), Minus(c, a));
        const double area = 0.5 * std::sqrt(static_cast<double>(Dot(square, square)));

        m_areaUpTo.push_back(Area() + area);
    }
}

auto EmitSurface::CornerOf(const Part& part, size_t vertex) -> Corner
{
    const float* at = part.mesh->data() + vertex * static_cast<size_t>(kVertexFloats);
    const Vec3 normal{at[3], at[4], at[5]};
    Vec3 sized{};
    for (size_t axis = 0; axis < 3; ++axis)
        sized[axis] =
            at[axis] * part.placed.size.scale[axis] + normal[axis] * part.placed.size.thickness;

    return {MovePoint(part.placed.transform, sized), normal};
}

auto EmitSurface::PointAt(const SurfacePick& pick) const -> SurfacePoint
{
    // The first triangle that ends past the picked area: never one with no area of its own.
    const double area = static_cast<double>(pick.triangle) * Area();
    const auto found = std::ranges::upper_bound(m_areaUpTo, area);
    const auto triangle =
        std::min(static_cast<size_t>(found - m_areaUpTo.begin()), m_areaUpTo.size() - 1);
    const auto after = std::ranges::upper_bound(m_parts, triangle, {}, &Part::firstTriangle);
    const Part& part = *(after - 1);

    const size_t first = (triangle - part.firstTriangle) * 3;
    const Corner a = CornerOf(part, first);
    const Corner b = CornerOf(part, first + 1);
    const Corner c = CornerOf(part, first + 2);

    // The square root spreads them evenly: a triangle narrows towards its corner `a`.
    const float fromA = std::sqrt(pick.across);
    const Vec3 shares{1.0f - fromA, fromA * (1.0f - pick.along), fromA * pick.along};

    return {Mix(a.position, b.position, c.position, shares),
            NormalUnder(part.placed.transform, Mix(a.normal, b.normal, c.normal, shares))};
}

} // namespace gv::scene3d

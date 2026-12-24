// Each 3D object's triangles (scene3d/Meshes.hpp): how many, which way they face, their size and their UVs.

#include "scene3d/Meshes.hpp"

#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>

using namespace gv;
using model::NodeType;
using scene3d::DrawnObject;
using scene3d::Vec3;

namespace {

const DrawnObject kBox{NodeType::Box, "box-1", {{"sizeX", 2.f}, {"sizeY", 4.f}, {"sizeZ", 6.f}}};
const DrawnObject kSphere{NodeType::Sphere, "sphere-1", {{"radius", 2.f}, {"detail", 16.f}}};
const DrawnObject kPlane{NodeType::Plane,
                         "plane-1",
                         {{"sizeX", 4.f}, {"sizeZ", 6.f}, {"divisions", 3.f}}};
const DrawnObject kTorus{NodeType::Torus,
                         "torus-1",
                         {{"ringRadius", 2.f}, {"tubeRadius", 0.5f}, {"detail", 16.f}}};

/// A mesh vertex at its size, as the triangles pass's vertex shader places it.
struct Vertex {
    Vec3 position, normal;
    float u{0.f}, v{0.f};
};

auto VerticesOf(const DrawnObject& object) -> std::vector<Vertex>
{
    const auto mesh = scene3d::MeshOf(object);
    const auto size = scene3d::MeshSizeOf(object);
    std::vector<Vertex> vertices;

    for (size_t at = 0; at < mesh.size(); at += scene3d::kVertexFloats)
    {
        Vertex vertex{{}, {mesh[at + 3], mesh[at + 4], mesh[at + 5]}, mesh[at + 6], mesh[at + 7]};
        for (size_t axis = 0; axis < 3; ++axis)
            vertex.position[axis] =
                mesh[at + axis] * size.scale[axis] + vertex.normal[axis] * size.thickness;
        vertices.push_back(vertex);
    }
    return vertices;
}

auto Subtract(Vec3 a, Vec3 b) -> Vec3
{
    return {a[0] - b[0], a[1] - b[1], a[2] - b[2]};
}

auto Dot(Vec3 a, Vec3 b) -> float
{
    return a[0] * b[0] + a[1] * b[1] + a[2] * b[2];
}

auto Cross(Vec3 a, Vec3 b) -> Vec3
{
    return {a[1] * b[2] - a[2] * b[1], a[2] * b[0] - a[0] * b[2], a[0] * b[1] - a[1] * b[0]};
}

auto Length(Vec3 a) -> float
{
    return std::sqrt(Dot(a, a));
}

auto TriangleCount(DrawnObject object, const char* setting, float value) -> size_t
{
    object.params[setting] = value;
    return scene3d::MeshOf(object).size() / scene3d::kVertexFloats / 3;
}

} // namespace

TEST_CASE("meshes: detail sets how many triangles, and nothing else rebuilds one", "[scene3d]")
{
    CHECK(VerticesOf(kBox).size() == 12 * 3);
    CHECK(TriangleCount(kSphere, "detail", 16.f) == 16 * 7 * 2); // single triangles at the poles
    CHECK(TriangleCount(kSphere, "detail", 3.f) == 6);
    CHECK(TriangleCount(kPlane, "divisions", 1.f) == 2);
    CHECK(TriangleCount(kPlane, "divisions", 5.f) == 5 * 5 * 2);
    CHECK(TriangleCount(kTorus, "detail", 16.f) == 16 * 8 * 2);
    CHECK(TriangleCount(kTorus, "detail", 3.f) == 3 * 3 * 2);
    // A wire moves detail smoothly: the mesh changes at whole numbers only.
    CHECK(TriangleCount(kPlane, "divisions", 4.8f) == 5 * 5 * 2);

    for (const DrawnObject& object : {kBox, kSphere, kPlane, kTorus})
    {
        INFO(object.nodeId);
        DrawnObject resized = object;
        for (auto& [name, value] : resized.params)
        {
            if (name != "detail" && name != "divisions")
                value *= 1.5f;
        }
        CHECK(scene3d::MeshDetail(resized) == scene3d::MeshDetail(object));
        CHECK(scene3d::MeshOf(resized) == scene3d::MeshOf(object));
        CHECK(scene3d::MeshSizeOf(resized) != scene3d::MeshSizeOf(object));
    }
}

TEST_CASE("meshes: every triangle faces the way its normals point", "[scene3d]")
{
    for (const DrawnObject& object : {kBox, kSphere, kPlane, kTorus})
    {
        INFO(object.nodeId);
        const auto vertices = VerticesOf(object);
        for (size_t at = 0; at + 2 < vertices.size(); at += 3)
        {
            const Vertex &a = vertices[at], &b = vertices[at + 1], &c = vertices[at + 2];
            const Vec3 facing =
                Cross(Subtract(b.position, a.position), Subtract(c.position, a.position));
            CHECK(Length(facing) > 1e-3f); // none is a sliver, so each has a surface
            CHECK(Dot(facing, a.normal) + Dot(facing, b.normal) + Dot(facing, c.normal) > 0.f);
        }
    }
}

TEST_CASE("meshes: each has its size, and its normals point outward", "[scene3d]")
{
    for (const Vertex& at : VerticesOf(kBox))
    {
        CHECK(std::abs(at.position[0]) == 1.f);
        CHECK(std::abs(at.position[1]) == 2.f);
        CHECK(std::abs(at.position[2]) == 3.f);
        CHECK(Dot(at.position, at.normal) > 0.f);
    }
    for (const Vertex& at : VerticesOf(kSphere))
    {
        CHECK(std::abs(Length(at.position) - 2.f) < 1e-4f);
        CHECK(std::abs(Dot(at.position, at.normal) - 2.f) < 1e-4f);
    }
    for (const Vertex& at : VerticesOf(kPlane))
    {
        CHECK(std::abs(at.position[0]) <= 2.f);
        CHECK(at.position[1] == 0.f);
        CHECK(std::abs(at.position[2]) <= 3.f);
        CHECK(at.normal == Vec3{0.f, 1.f, 0.f});
    }
    for (const Vertex& at : VerticesOf(kTorus))
    {
        // Every vertex is a tube radius from the ring, out along its normal.
        const float across = std::hypot(at.position[0], at.position[1]);
        CHECK(std::abs(std::hypot(across - 2.f, at.position[2]) - 0.5f) < 1e-4f);
        CHECK(std::abs(Length(at.normal) - 1.f) < 1e-4f);
    }
}

TEST_CASE("meshes: UVs cover 0..1, with no jump inside a triangle", "[scene3d]")
{
    struct Cells {
        DrawnObject object;
        float across, up;
    };
    for (const auto& [object, across, up] :
         {Cells{kBox, 1.f, 1.f}, {kSphere, 16.f, 8.f}, {kPlane, 3.f, 3.f}, {kTorus, 16.f, 8.f}})
    {
        INFO(object.nodeId);
        const auto vertices = VerticesOf(object);
        const auto [leftmost, rightmost] = std::ranges::minmax(vertices, {}, &Vertex::u);
        const auto [lowest, highest] = std::ranges::minmax(vertices, {}, &Vertex::v);
        CHECK(leftmost.u == 0.f);
        CHECK(rightmost.u == 1.f);
        CHECK(lowest.v == 0.f);
        CHECK(highest.v == 1.f);

        // Neighbouring corners are at most a cell apart, across the seam too.
        for (size_t at = 0; at < vertices.size(); ++at)
        {
            const Vertex& next = vertices[at - at % 3 + (at + 1) % 3];
            CHECK(std::abs(next.u - vertices[at].u) <= 1.f / across + 1e-5f);
            CHECK(std::abs(next.v - vertices[at].v) <= 1.f / up + 1e-5f);
        }
    }
}

TEST_CASE("meshes: a picture on a sphere, a plane or a torus reads the right way round", "[scene3d]")
{
    // Seen from the default camera's side (+z), u runs right and v runs up; the picture's middle is in front.
    for (const Vertex& at : VerticesOf(kSphere))
    {
        if (at.u == 0.5f && at.v == 0.5f)
            CHECK(at.position[2] > 1.99f);
        if (at.u == 0.75f && at.v == 0.5f)
            CHECK(at.position[0] > 1.99f);
        if (at.v == 1.f)
            CHECK(at.position[1] > 1.99f);
        if (at.v == 0.f || at.v == 1.f) // a pole, in the middle of its triangle's 16th of the picture
            CHECK(std::abs(std::fmod(at.u * 16.f, 1.f) - 0.5f) < 1e-3f);
    }
    for (const Vertex& at : VerticesOf(kPlane)) // seen from above, its top edge further away
    {
        CHECK(std::abs(at.position[0] - (at.u - 0.5f) * 4.f) < 1e-5f);
        CHECK(std::abs(at.position[2] - (0.5f - at.v) * 6.f) < 1e-5f);
    }
    for (const Vertex& at : VerticesOf(kTorus)) // the ring's lowest part, the tube 1 across there
    {
        if (at.u == 0.5f && at.v == 0.5f) // the middle: in front
            CHECK(at.position[2] > 0.49f);
        if (at.u == 0.5f && at.v == 0.75f) // higher in the picture, higher on the tube
            CHECK(std::abs(at.position[1] + 1.5f) < 1e-4f);
        if (at.u == 0.625f && at.v == 0.5f)
            CHECK(at.position[0] > 1.f);
    }
}

// Framing 3D objects for a picture of them on their own (scene3d/Framing.hpp): all of them in it,
// and filling it, whatever their size and wherever they are.

#include "model/Graph.hpp"
#include "scene3d/Framing.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/Meshes.hpp"

#include <catch2/catch_approx.hpp>
#include <catch2/catch_test_macros.hpp>

#include <algorithm>
#include <cmath>
#include <limits>

using namespace gv;
using Catch::Approx;
using model::NodeType;
using scene3d::DrawnObject;
using scene3d::Scene;
using scene3d::Vec3;

namespace {

auto Box(float x, float y, float z, Vec3 at = {}) -> DrawnObject
{
    DrawnObject box{NodeType::Box, "box", {{"sizeX", x}, {"sizeY", y}, {"sizeZ", z}}};
    std::ranges::copy(at, box.transform.begin() + 12);
    return box;
}

/// `object`'s vertices in the world, as the triangles are drawn.
auto VerticesOf(const DrawnObject& object) -> std::vector<Vec3>
{
    const auto mesh = scene3d::MeshOf(object);
    const auto [scale, thickness] = scene3d::MeshSizeOf(object);
    std::vector<Vec3> vertices;
    for (size_t at = 0; at < mesh.size(); at += scene3d::kVertexFloats)
    {
        Vec3 point{};
        for (size_t axis = 0; axis < 3; ++axis)
            point[axis] = mesh[at + axis] * scale[axis] + mesh[at + 3 + axis] * thickness;
        vertices.push_back(scene3d::MovePoint(object.transform, point));
    }
    return vertices;
}

/// How far from the middle of a 16:9 picture `scene`'s furthest vertex is, 1 being its edge; 100
/// for one the camera's near or far plane hides.
auto FurthestFromMiddle(const Scene& scene) -> float
{
    const Vec3 eye = scene3d::Rounded(scene3d::EyeOf(scene.camera, {}));
    const auto toPicture = scene3d::Multiply(scene3d::ProjectionMatrix(scene.camera, 16.f / 9.f),
                                             scene3d::ViewMatrix(scene.camera, eye));
    float furthest = 0.f;
    for (const DrawnObject& object : scene.objects)
    {
        for (const Vec3& point : VerticesOf(object))
        {
            std::array<float, 4> clip{};
            for (size_t row = 0; row < 4; ++row)
                clip[row] = toPicture[row] * point[0] + toPicture[4 + row] * point[1] +
                            toPicture[8 + row] * point[2] + toPicture[12 + row];
            const bool isHidden = clip[3] <= 0.f || std::abs(clip[2]) >= clip[3];
            const float off = std::max(std::abs(clip[0]), std::abs(clip[1])) / clip[3];
            furthest = std::max(furthest, isHidden ? 100.f : off);
        }
    }
    return furthest;
}

auto FrameAll(Scene scene, float turn = 0.f) -> Scene
{
    const auto ball = scene3d::BallAround(scene);
    REQUIRE(ball);
    return scene3d::Framed(std::move(scene), *ball, turn);
}

/// The field of a sphere of this radius, as a Field shape's.
auto SphereField(float radius) -> scene3d::ObjectField
{
    model::Graph graph;
    const std::string sphere = model::AddNode(graph, NodeType::FieldDistance, 0.f, 0.f);
    for (const auto& param : model::ParamsFor(*graph.Find(sphere)))
    {
        if (std::string(param.name) == "radius")
            param.set(*graph.Find(sphere), param, radius);
    }
    auto program = field::Compile(graph, sphere);
    REQUIRE(program.error.empty());
    auto uniforms = field::UniformValues(program, graph, {});
    return {std::move(program), std::move(uniforms)};
}

} // namespace

TEST_CASE("framing: every kind of object fits its ball, and fills it", "[scene3d][previews]")
{
    const DrawnObject kinds[] = {
        Box(1.f, 4.f, 2.f, {30.f, -5.f, 2.f}),
        {NodeType::Sphere, "sphere", {{"radius", 3.f}, {"detail", 48.f}}},
        {NodeType::Plane, "plane", {{"sizeX", 10.f}, {"sizeZ", 4.f}, {"divisions", 2.f}}},
        {NodeType::Torus, "torus", {{"ringRadius", 2.f}, {"tubeRadius", 0.5f}, {"detail", 48.f}}},
    };
    for (const DrawnObject& object : kinds)
    {
        CAPTURE(object.nodeId);
        const auto ball = scene3d::BallAround(Scene{.objects = {object}});
        REQUIRE(ball);

        float furthest = 0.f;
        for (const Vec3& at : VerticesOf(object))
            furthest =
                std::max(furthest, std::hypot(at[0] - ball->middle[0], at[1] - ball->middle[1],
                                              at[2] - ball->middle[2]));
        CHECK(furthest == Approx(ball->radius).epsilon(0.01));
    }
}

TEST_CASE("framing: tiny, flat, very large and far-off objects are all seen whole",
          "[scene3d][previews]")
{
    const DrawnObject objects[] = {
        Box(1.f, 1.f, 1.f),         Box(0.002f, 0.002f, 0.002f),
        Box(1000.f, 1e-3f, 1000.f), Box(50000.f, 20000.f, 50000.f),
        Box(1e-3f, 80.f, 1e-3f),    Box(2.f, 2.f, 2.f, {5000.f, -300.f, 900.f}),
    };
    for (const DrawnObject& object : objects)
    {
        CAPTURE(object.params, object.transform);
        for (const float turn : {0.f, 45.f, 200.f})
        {
            const float furthest = FurthestFromMiddle(FrameAll({.objects = {object}}, turn));
            CHECK(furthest <= 1.f);
            CHECK(furthest > 0.4f);
        }
    }
}

TEST_CASE("framing: several objects are framed together", "[scene3d][previews]")
{
    const Scene both{
        .objects = {Box(1.f, 1.f, 1.f, {-9.f, 0.f, 0.f}), Box(1.f, 1.f, 1.f, {9.f, 2.f, 0.f})}};
    CHECK(FurthestFromMiddle(FrameAll(both)) <= 1.f);
    const auto ball = scene3d::BallAround(both);
    CHECK(ball->middle[0] == Approx(0.f).margin(1e-4));
    CHECK(ball->middle[1] == Approx(1.f));
}

TEST_CASE("framing: one point is stood back from; nothing at all, or nowhere, has no ball",
          "[scene3d][previews]")
{
    CHECK_FALSE(scene3d::BallAround(Scene{}));
    CHECK_FALSE(scene3d::BallAround(std::vector<Vec3>{{0.f, INFINITY, 0.f}}));

    const Scene point = FrameAll({.objects = {Box(0.f, 0.f, 0.f, {4.f, 5.f, 6.f})}});
    const Vec3& eye = point.camera.position;
    const float away = std::hypot(eye[0] - 4.f, eye[1] - 5.f, eye[2] - 6.f);
    CHECK(away > 1.f);
    CHECK(away < 10.f);
    CHECK(FurthestFromMiddle(point) == Approx(0.f).margin(1e-3));
}

TEST_CASE("framing: a box is as big in the picture however it's turned", "[scene3d][previews]")
{
    DrawnObject box = Box(1.f, 1.f, 1.f);
    const auto level = scene3d::BallAround(Scene{.objects = {box}});
    box.transform = scene3d::TransformMatrix({.rotateX = 30.f, .rotateZ = 45.f});
    const auto turned = scene3d::BallAround(Scene{.objects = {box}});
    CHECK(turned->radius == Approx(level->radius));
}

TEST_CASE("framing: the shape a field makes is looked for, small or large", "[scene3d][previews]")
{
    for (const float radius : {0.3f, 1.f, 6.f, 20.f})
    {
        CAPTURE(radius);
        const DrawnObject shape{.kind = NodeType::FieldShape, .field = SphereField(radius)};
        const auto ball = scene3d::BallAround(Scene{.objects = {shape}});
        REQUIRE(ball);
        CHECK(ball->middle[1] == Approx(0.f).margin(radius * 0.05));
        CHECK(ball->radius >= radius);
        CHECK(ball->radius < radius * 2.3f); // a cube's corners are 1.73 times as far
    }

    const DrawnObject missing{.kind = NodeType::FieldShape, .field = SphereField(0.f)};
    CHECK(scene3d::BallAround(Scene{.objects = {missing}})->radius == Approx(std::sqrt(3.f)));
}

TEST_CASE("framing: only the default sun comes round with the camera", "[scene3d][previews]")
{
    Scene scene{.objects = {Box(1.f, 1.f, 1.f)}};
    scene.lights.push_back({.direction = {0.f, 0.f, 1.f}});
    const Vec3 seenFrom = FrameAll(scene, 90.f).lights[0].direction;
    CHECK(seenFrom[0] == Approx(-1.f)); // clockwise from above, as the camera went

    scene.lights[0].nodeId = "light";
    CHECK(FrameAll(scene, 90.f).lights[0].direction == scene.lights[0].direction);
}

TEST_CASE("framing: a dot blown far off doesn't make the others tiny", "[scene3d][previews]")
{
    std::vector<Vec3> dots;
    for (int dot = 0; dot < 100; ++dot)
        dots.push_back({static_cast<float>(dot % 10), static_cast<float>(dot / 10), 0.f});

    CHECK(scene3d::BallAround(scene3d::WithoutStrays(dots))->radius < 7.f);
    dots.push_back({5000.f, 0.f, 0.f});
    dots.push_back({0.f, std::numeric_limits<float>::infinity(), 0.f});
    const auto kept = scene3d::WithoutStrays(dots);
    CHECK(kept.size() >= 90);
    CHECK(scene3d::BallAround(kept)->radius < 7.f);

    CHECK(scene3d::WithoutStrays({}).empty());
    CHECK(scene3d::WithoutStrays({{3.f, 0.f, 0.f}}).size() == 1);
}

TEST_CASE("framing: moving dots keep their frame until they leave it", "[scene3d][previews]")
{
    const scene3d::Ball first = scene3d::SteadyBall(std::nullopt, {{0.f, 0.f, 0.f}, 1.f});
    CHECK(first.radius > 1.05f);
    CHECK(first.radius < 1.3f);

    const auto isKept = [&](const scene3d::Ball& now) {
        const scene3d::Ball shown = scene3d::SteadyBall(first, now);
        return shown.middle == first.middle && shown.radius == first.radius;
    };
    CHECK(isKept({{0.05f, 0.f, 0.f}, 1.02f}));
    CHECK(isKept({{0.f, 0.f, 0.f}, 0.8f}));
    CHECK_FALSE(isKept({{0.f, 0.f, 0.f}, 1.5f}));  // grown out of it
    CHECK_FALSE(isKept({{0.6f, 0.f, 0.f}, 1.0f})); // moved out of it
    CHECK_FALSE(isKept({{0.f, 0.f, 0.f}, 0.3f}));  // far too small in it
    CHECK(scene3d::SteadyBall(first, {{0.f, 2.f, 0.f}, 1.5f}).middle[1] == 2.f);
}

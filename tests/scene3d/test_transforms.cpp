// Where a Transform and a Join objects put 3D objects and lights, as a Camera sees them (scene3d/Scene3d.hpp).

#include "nodes/NodeTestKit.hpp"

#include "model/Groups.hpp"
#include "model/SceneObjects.hpp"
#include "scene3d/Geometry.hpp"
#include "scene3d/Scene3d.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;
using model::TransformParams;
using scene3d::Matrix;
using scene3d::Vec3;

namespace {

void CheckPoint(Vec3 point, Vec3 expected)
{
    INFO("got " << point[0] << ", " << point[1] << ", " << point[2]);
    for (size_t axis = 0; axis < 3; ++axis)
        CHECK_THAT(point[axis], WithinAbs(expected[axis], 1e-5));
}

auto AddTransform(test::NodeScene& scene, const std::string& object, const TransformParams& params)
    -> std::string
{
    const std::string id = scene.Add(NodeType::Transform, [&](model::Node& node) {
        model::ParamsOf<TransformParams>(node) = params;
    });
    REQUIRE(model::Connect(scene.Graph(), object, id, 0));
    return id;
}

/// What a new Camera with `object` wired into it sees.
auto SeenThrough(test::NodeScene& scene,
                 const std::string& object,
                 const model::SignalValues& signals = {}) -> scene3d::Scene
{
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), object, camera, 0));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    // What the engine keeps of the graph shows it the same scene.
    const auto part = scene3d::CameraGraph(scene.Graph(), scene.Node(camera));
    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera), signals);
    CHECK(scene3d::SceneOf(part, *part.Find(camera), signals) == seen);
    return seen;
}

} // namespace

TEST_CASE("transforms: scaled, then rotated, then moved", "[scene3d]")
{
    const Matrix matrix =
        scene3d::TransformMatrix({.moveX = 10.f, .rotateZ = 90.f, .scale = 2.f, .scaleX = 3.f});
    CheckPoint(scene3d::MovePoint(matrix, {1.f, 0.f, 0.f}), {10.f, 6.f, 0.f});
    CheckPoint(scene3d::MovePoint(matrix, {0.f, 1.f, 0.f}), {8.f, 0.f, 0.f});
    CheckPoint(scene3d::MovePoint(matrix, {0.f, 0.f, 1.f}), {10.f, 0.f, 2.f});
}

TEST_CASE("transforms: each rotation turns about its own axis, X first, then Y, then Z",
          "[scene3d]")
{
    CheckPoint(scene3d::MovePoint(scene3d::TransformMatrix({.rotateX = 90.f}), {0.f, 1.f, 0.f}),
               {0.f, 0.f, 1.f});
    CheckPoint(scene3d::MovePoint(scene3d::TransformMatrix({.rotateY = 90.f}), {0.f, 0.f, 1.f}),
               {1.f, 0.f, 0.f});
    CheckPoint(scene3d::MovePoint(scene3d::TransformMatrix({.rotateZ = 90.f}), {1.f, 0.f, 0.f}),
               {0.f, 1.f, 0.f});
    // Up, tipped forwards by X, then turned to the right by Y.
    CheckPoint(scene3d::MovePoint(scene3d::TransformMatrix({.rotateX = 90.f, .rotateY = 90.f}),
                                  {0.f, 1.f, 0.f}),
               {1.f, 0.f, 0.f});
}

TEST_CASE("transforms: a Transform of a Transform moves the moved object", "[scene3d]")
{
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::Box);
    const std::string moved = AddTransform(scene, box, {.moveX = 1.f});
    const std::string spun = AddTransform(scene, moved, {.rotateZ = 90.f, .scale = 2.f});

    const auto seen = SeenThrough(scene, spun);
    REQUIRE(seen.objects.size() == 1);
    CHECK(seen.objects[0].nodeId == box);
    CHECK(seen.objects[0].params.at("sizeX") == 1.f); // its size stays its own
    CheckPoint(scene3d::MovePoint(seen.objects[0].transform, {0.f, 0.f, 0.f}), {0.f, 2.f, 0.f});
}

TEST_CASE("transforms: two objects joined move as one, and an object can be seen twice",
          "[scene3d]")
{
    test::NodeScene scene;
    const std::string box = scene.Add(NodeType::Box);
    const std::string aside = AddTransform(scene, box, {.moveX = 2.f});
    const std::string join = scene.Add(NodeType::JoinObjects);
    REQUIRE(model::Connect(scene.Graph(), box, join, 0));
    REQUIRE(model::Connect(scene.Graph(), aside, join, 1));

    const auto seen =
        SeenThrough(scene, AddTransform(scene, join, {.moveY = 1.f, .rotateY = 180.f}));
    REQUIRE(seen.objects.size() == 2);
    CHECK(seen.objects[0].nodeId == box);
    CHECK(seen.objects[1].nodeId == box);
    CheckPoint(scene3d::MovePoint(seen.objects[0].transform, {0.f, 0.f, 0.f}), {0.f, 1.f, 0.f});
    CheckPoint(scene3d::MovePoint(seen.objects[1].transform, {0.f, 0.f, 0.f}), {-2.f, 1.f, 0.f});
}

TEST_CASE("transforms: a point light is moved, a sun is turned", "[scene3d]")
{
    test::NodeScene scene;
    const std::string sun = scene.Add(NodeType::Light, [](model::Node& node) {
        auto& params = model::ParamsOf<model::LightParams>(node);
        params.turn = 180.f; // behind the default camera, on the horizon
        params.tilt = 0.f;
    });
    const std::string point = scene.Add(NodeType::Light, [](model::Node& node) {
        auto& params = model::ParamsOf<model::LightParams>(node);
        params.kind = model::LightKind::Point;
        params.x = 1.f;
        params.y = 0.f;
    });
    const TransformParams place{.moveY = 5.f, .rotateY = 90.f, .scale = 3.f};

    const auto sunlit = SeenThrough(scene, AddTransform(scene, sun, place));
    CHECK(sunlit.objects.empty());
    REQUIRE(sunlit.lights.size() == 1);
    CheckPoint(sunlit.lights[0].direction, {1.f, 0.f, 0.f}); // still a unit long

    const auto lit = SeenThrough(scene, AddTransform(scene, point, place));
    REQUIRE(lit.lights.size() == 1);
    CheckPoint(lit.lights[0].position, {0.f, 5.f, -3.f});
}

TEST_CASE("transforms: an LFO spins an object", "[scene3d]")
{
    test::NodeScene scene;
    const std::string transform = AddTransform(scene, scene.Add(NodeType::Box), {});
    const std::string lfo = scene.Add(NodeType::Lfo);
    const int rotateY = model::ParamIndex(scene.Node(transform), "rotateY");
    REQUIRE(model::Connect(scene.Graph(), lfo, transform,
                           model::ParamInput(scene.Node(transform), rotateY)));

    // A quarter turn past the middle.
    const auto seen = SeenThrough(scene, transform, {{lfo, 0.75f}});
    REQUIRE(seen.objects.size() == 1);
    CheckPoint(scene3d::MovePoint(seen.objects[0].transform, {0.f, 0.f, 1.f}), {1.f, 0.f, 0.f});
}

TEST_CASE("transforms: a Transform or a Join objects with nothing wired in adds nothing",
          "[scene3d]")
{
    test::NodeScene scene;
    const auto seen = SeenThrough(scene, scene.Add(NodeType::Transform));
    CHECK(seen.objects.empty());
    CHECK(seen.lights[0].nodeId.empty()); // the default sun
    CHECK(SeenThrough(scene, scene.Add(NodeType::JoinObjects)).objects.empty());
}

TEST_CASE("transforms: a Camera counts the lights that reach it through Transforms", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string light = AddTransform(scene, scene.Add(NodeType::Light), {});
    REQUIRE(model::Connect(scene.Graph(), AddTransform(scene, light, {}), camera, 0));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, 1));
    CHECK(model::CountObjects(scene.Graph(), scene.Node(camera)) == model::ObjectCount{1, 1});
}

TEST_CASE("transforms: a Group with a Transform inside doesn't pass for one", "[scene3d]")
{
    test::NodeScene scene;
    const std::string transform = AddTransform(scene, scene.Add(NodeType::Light), {});
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), transform, camera, 0));
    CHECK(model::HandsOnObjects(scene.Node(transform)));

    // Its pins take and give a 3D object, but what it hands on depends on what's inside.
    const std::string group = model::GroupNodes(scene.Graph(), {transform});
    REQUIRE(model::OutputKind(scene.Node(group)) == model::PortKind::Scene3D);
    CHECK_FALSE(model::HandsOnObjects(scene.Node(group)));
}

TEST_CASE("transforms: empty Join objects wired many times into each other are walked once each",
          "[scene3d]")
{
    test::NodeScene scene;
    std::string join = scene.Add(NodeType::JoinObjects);

    // 64 to the power of 5 ways to the first: walking each would take minutes.
    for (int level = 0; level < 5; ++level)
    {
        const std::string next = scene.Add(NodeType::JoinObjects);
        for (int input = 0; input < model::kMaxCameraObjects; ++input)
            REQUIRE(model::Connect(scene.Graph(), join, next, input));
        join = next;
    }
    CHECK(SeenThrough(scene, join).objects.empty());
}

TEST_CASE("transforms: Field shapes go through Transforms and Join objects, their fields kept once",
          "[scene3d]")
{
    test::NodeScene scene;
    auto& graph = scene.Graph();
    const std::string shape = scene.Add(NodeType::FieldShape);
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Noise), shape, 0));
    const std::string grown = AddTransform(scene, shape, {.moveX = 1.f, .scale = 2.f});
    const std::string turned = AddTransform(scene, shape, {.moveX = -3.f, .rotateY = 90.f});

    const std::string join = scene.Add(NodeType::JoinObjects);
    const std::vector<std::string> joined{grown, turned, scene.Add(NodeType::Box)};
    for (int input = 0; input < 3; ++input)
        REQUIRE(model::Connect(graph, joined[static_cast<size_t>(input)], join, input));

    const auto seen = SeenThrough(scene, join);
    REQUIRE(seen.objects.size() == 3);
    CHECK(seen.objects[0].field);
    CHECK(seen.objects[0].field == seen.objects[1].field); // one shape, in two places
    CheckPoint(scene3d::MovePoint(seen.objects[0].transform, {1.f, 0.f, 0.f}), {3.f, 0.f, 0.f});
    CheckPoint(scene3d::MovePoint(seen.objects[1].transform, {0.f, 0.f, 1.f}), {-2.f, 0.f, 0.f});
    CHECK_FALSE(seen.objects[2].field);
}

TEST_CASE("transforms: a Camera draws only so many objects made by fields, and all the others",
          "[scene3d]")
{
    test::NodeScene scene;
    auto& graph = scene.Graph();
    const std::string shape = scene.Add(NodeType::FieldShape);
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Noise), shape, 0));

    constexpr int kTooMany = model::kMaxCameraFieldObjects + 3;
    const std::string join = scene.Add(NodeType::JoinObjects);
    for (int input = 0; input < kTooMany; ++input)
        REQUIRE(model::Connect(graph, shape, join, input));
    REQUIRE(model::Connect(graph, scene.Add(NodeType::Box), join, kTooMany));

    const auto seen = SeenThrough(scene, join);
    CHECK(seen.objects.size() == model::kMaxCameraFieldObjects + 1);
    CHECK(seen.objects.back().kind == NodeType::Box);
    CHECK(model::CountObjects(graph, scene.Node(join)) ==
          model::ObjectCount{.drawn = kTooMany + 1, .madeByFields = kTooMany});
}

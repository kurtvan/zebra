// What a Camera sees (scene3d/Scene3d.hpp): its 3D objects, drawn or glowing, described.

#include "nodes/NodeTestKit.hpp"

#include "scene3d/Scene3d.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::NodeType;

TEST_CASE("scene3d: a Box into a Camera, lit by the default sun", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera, [](model::Node& n) { model::ParamsOf<model::CameraParams>(n).fieldOfView = 50.f; });
    const std::string box = scene.Add(NodeType::Box, [](model::Node& n) { model::ParamsOf<model::BoxParams>(n).sizeY = 2.f; });
    REQUIRE(model::Connect(scene.Graph(), box, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    REQUIRE(seen.objects.size() == 1);
    CHECK(seen.objects[0] == scene3d::DrawnObject{NodeType::Box, box, {{"sizeX", 1.f}, {"sizeY", 2.f}, {"sizeZ", 1.f}}});
    CHECK(seen.camera == scene3d::CameraView{{0.f, 1.f, 5.f}, 0.f, 0.f, 50.f, 0.f, {0.f, 0.f, 0.f}});
    REQUIRE(seen.lights.size() == 1);
    CHECK(seen.lights[0].nodeId.empty()); // the default
    CHECK(seen.lights[0].kind == model::LightKind::Sun);

    // A Number wire moves what it sees.
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, box, model::ParamInput(scene.Node(box), 0)));
    CHECK(scene3d::SceneOf(scene.Graph(), scene.Node(camera), {{lfo, 0.f}}).objects[0].params.at("sizeX") < 1.f);
}

TEST_CASE("scene3d: a light, a box and a light, in that order: the box drawn, lit by the two", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string sun = scene.Add(NodeType::Light, [](model::Node& n) {
        auto& params = model::ParamsOf<model::LightParams>(n);
        params.turn = 90.f; // to the right, on the horizon
        params.tilt = 0.f;
        params.brightness = 2.f;
        params.blue = 0.5f;
    });
    const std::string point = scene.Add(NodeType::Light, [](model::Node& n) {
        model::ParamsOf<model::LightParams>(n) = {model::LightKind::Point, 1.f, 0.f, 0.f, 1.f, 0.f, 0.f, 1.f, 2.f, 3.f};
    });
    const std::string box = scene.Add(NodeType::Box);
    REQUIRE(model::Connect(scene.Graph(), point, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), box, camera, 1));
    REQUIRE(model::Connect(scene.Graph(), sun, camera, 2));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    REQUIRE(seen.objects.size() == 1);
    CHECK(seen.objects[0].nodeId == box);
    REQUIRE(seen.lights.size() == 2);
    CHECK(seen.lights[0].nodeId == point);
    CHECK(seen.lights[0].kind == model::LightKind::Point);
    CHECK(seen.lights[0].position == scene3d::Vec3{1.f, 2.f, 3.f});
    CHECK(seen.lights[0].colour == scene3d::Vec3{1.f, 0.f, 0.f});
    CHECK(seen.lights[1].nodeId == sun);
    CHECK(seen.lights[1].colour == scene3d::Vec3{2.f, 2.f, 1.f});
    CHECK_THAT(seen.lights[1].direction[0], WithinAbs(1.0, 1e-6));
    CHECK_THAT(seen.lights[1].direction[1], WithinAbs(0.0, 1e-6));
    CHECK_THAT(seen.lights[1].direction[2], WithinAbs(0.0, 1e-6));
}

TEST_CASE("scene3d: a Camera with nothing wired draws nothing, under the default sun", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    CHECK(seen.objects.empty());
    REQUIRE(seen.lights.size() == 1);
    CHECK(seen.lights[0].nodeId.empty());
    CHECK(seen.camera == scene3d::CameraView{{0.f, 1.f, 5.f}, 0.f, 0.f, 60.f, 0.f, {0.f, 0.f, 0.f}});
}

TEST_CASE("scene3d: the default sun is behind and above the default camera, so a box's front is lit", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, 0));
    const auto seen = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    REQUIRE(seen.lights.size() == 1);
    const auto& towards = seen.lights[0].direction; // towards the sun
    // The camera looks along -z from +z: the sun is behind it (+z), above it (+y), and off to one side.
    CHECK(seen.camera.turn == 0.f);
    CHECK(towards[2] > 0.5f);
    CHECK(towards[1] > 0.5f);
    CHECK(std::abs(towards[0]) > 0.2f);
    // A Light node starts as the same sun.
    const std::string light = scene.Add(NodeType::Light);
    REQUIRE(model::Connect(scene.Graph(), light, camera, 1));
    const auto lit = scene3d::SceneOf(scene.Graph(), scene.Node(camera));
    REQUIRE(lit.lights.size() == 1);
    CHECK_THAT(lit.lights[0].direction[2], WithinAbs(towards[2], 1e-6));
}

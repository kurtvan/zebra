// The Field ground node: model/nodes/FieldGroundNode.cpp, app/nodes/FieldGroundNode.cpp, and what a Camera sees
// of it (scene3d/Scene3d). Its pictures on the GPU: tests/gl/test_camera_fields.cpp.

#include "nodes/NodeTestKit.hpp"

#include "scene3d/Scene3d.hpp"

using namespace gv;
using model::FieldGroundParams;
using model::NodeType;

TEST_CASE("field ground: a height field in, a 3D object out: ground, in its colours",
          "[node:fieldGround]")
{
    test::NodeScene scene;
    auto& graph = scene.Graph();
    const std::string ground = scene.Add(NodeType::FieldGround, [](model::Node& node) {
        auto& params = model::ParamsOf<FieldGroundParams>(node);
        params.heightScale = 2.f;
        params.steepBlue = 1.f;
        params.low = -3.f;
    });
    const std::string camera = scene.Add(NodeType::Camera);
    CHECK(model::OutputKind(scene.Node(ground)) == model::PortKind::Scene3D);
    CHECK(model::InputKind(scene.Node(ground), 0) == model::PortKind::Field);
    CHECK(app::Ui(NodeType::FieldGround).folder == app::AddFolder::Scene3D);

    REQUIRE(model::Connect(graph, ground, camera, 0));
    REQUIRE(model::Connect(graph, camera, "viewport", 0));
    CHECK(scene3d::SceneOf(graph, scene.Node(camera)).objects.empty()); // no field yet: nothing

    REQUIRE(model::Connect(graph, scene.Add(NodeType::Noise), ground, 0));
    CHECK(model::ValidateGraph(graph).empty());
    const auto seen = scene3d::SceneOf(graph, scene.Node(camera));
    REQUIRE(seen.objects.size() == 1);
    REQUIRE(seen.objects[0].field);
    REQUIRE(seen.objects[0].field->ground);
    const scene3d::GroundSurface& surface = *seen.objects[0].field->ground;
    CHECK(surface.heightScale == 2.f);
    CHECK(surface.low == -3.f);
    CHECK(surface.steepColour == scene3d::Vec3{0.45f, 0.38f, 1.f});
}

TEST_CASE("field ground: its settings' ranges, and saved and read back", "[node:fieldGround]")
{
    const auto errors = test::ParamErrors(NodeType::FieldGround, [](model::Node& node) {
        model::ParamsOf<FieldGroundParams>(node).ceiling = 101.f;
    });
    CHECK(errors ==
          std::vector<std::string>{"Field ground: highest ground must be between 0 and 100."});

    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::FieldGround, [](model::Node& n) {
        model::ParamsOf<FieldGroundParams>(n) = {4.f, 9.f, 1.f, 2.f, .1f, .2f, .3f,
                                                 .4f, .5f, .6f, .7f, .8f, .9f, .25f};
    }));
    CHECK(test::RoundTrip(node) == node);
}

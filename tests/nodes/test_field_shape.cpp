// The Field shape node: model/nodes/FieldShapeNode.cpp, app/nodes/FieldShapeNode.cpp. What a Camera makes of
// it: tests/scene3d/test_scene3d.cpp and tests/gl/test_camera_fields.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::FieldShapeParams;
using model::NodeType;

TEST_CASE("field shape: a field in, a 3D object out, in the 3D folder", "[node:fieldShape]")
{
    test::NodeScene scene;
    const std::string shape = scene.Add(NodeType::FieldShape);
    const std::string camera = scene.Add(NodeType::Camera);
    const auto& node = scene.Node(shape);

    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::InputKind(node, 0) == model::PortKind::Field);
    CHECK(model::ParamsOf<FieldShapeParams>(node).level ==
          0.f); // where a distance field's surface is
    CHECK(app::Ui(NodeType::FieldShape).folder == app::AddFolder::Scene3D);

    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Noise), shape, 0));
    REQUIRE(model::Connect(scene.Graph(), shape, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    const std::string box = scene.Add(NodeType::Box);
    CHECK_FALSE(
        model::ConnectErrors(scene.Graph(), box, shape, 0).empty()); // not an object modifier
}

TEST_CASE("field shape: its settings' ranges, and saved and read back", "[node:fieldShape]")
{
    const auto errors = test::ParamErrors(NodeType::FieldShape, [](model::Node& node) {
        model::ParamsOf<FieldShapeParams>(node) = {11.f, 1.f, 0.f, 2.f};
    });
    CHECK(errors == std::vector<std::string>{"Field shape: level must be between -10 and 10.",
                                             "Field shape: blue must be between 0 and 1."});

    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::FieldShape, [](model::Node& n) {
        model::ParamsOf<FieldShapeParams>(n) = {0.5f, 0.1f, 0.2f, 0.3f};
    }));
    CHECK(test::RoundTrip(node) == node);
}

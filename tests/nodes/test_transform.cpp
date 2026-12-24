// The Transform node: model/nodes/TransformNode.cpp, app/nodes/TransformNode.cpp. Where it puts objects:
// scene3d/test_transforms.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"

using namespace gv;
using model::NodeType;
using model::TransformParams;

TEST_CASE("transform: a 3D object in, a 3D object out, all ten settings modulatable",
          "[node:transform]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Transform);
    const auto& node = scene.Node(id);
    CHECK(id == "transform-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::InputKind(node, 0) == model::PortKind::Scene3D);
    CHECK(model::InputCount(node) == 1 + 10);
    CHECK(model::ParamsOf<TransformParams>(node) == TransformParams{});
    CHECK(app::Ui(NodeType::Transform).folder == app::AddFolder::Scene3D);

    test::FakeNodeContext context(scene);
    const auto rows = app::NodeInputs(node, context);
    REQUIRE(rows.size() == 1);
    CHECK(rows[0].label == "Object");
}

TEST_CASE("transform: takes any 3D object, a light or another Transform too, and nothing else",
          "[node:transform]")
{
    test::NodeScene scene;
    const std::string transform = scene.Add(NodeType::Transform);
    for (NodeType type :
         {NodeType::Box, NodeType::Light, NodeType::Transform, NodeType::JoinObjects})
        CHECK(model::ConnectErrors(scene.Graph(), scene.Add(type), transform, 0).empty());

    const std::string video = scene.Add(NodeType::VideoSource);
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), video, transform, 0)) ==
          std::vector<std::string>{
              "Transform: this input takes a 3D object (a Box, a Light), not a picture."});
}

TEST_CASE("transform: its settings' ranges, and saved and read back", "[node:transform]")
{
    CHECK(test::ParamErrors(NodeType::Transform,
                            [](model::Node& node) {
                                auto& params = model::ParamsOf<TransformParams>(node);
                                params.moveY = 101.f;
                                params.rotateX = -181.f;
                                params.scale = 0.f;
                            }) ==
          std::vector<std::string>{"Transform: move Y must be between -100 and 100.",
                                   "Transform: rotate X must be between -180 and 180.",
                                   "Transform: scale must be between 0.01 and 100."});

    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Transform, [](model::Node& node) {
        model::ParamsOf<TransformParams>(node) = {1.f,  2.f, 3.f, 10.f, 20.f,
                                                  30.f, 2.f, 3.f, 4.f,  5.f};
    });
    CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));

    const auto [read, issues] = test::ReadNode(NodeType::Transform, {{"rotateY", 45}});
    CHECK(model::ParamsOf<TransformParams>(read).rotateY == 45.f);
    CHECK(model::ParamsOf<TransformParams>(read).scale == 1.f);
    CHECK(issues.empty());
}

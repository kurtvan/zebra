// The Box node: model/nodes/BoxNode.cpp, app/nodes/BoxNode.cpp. Into a Camera: test_camera.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::BoxParams;
using model::NodeType;

TEST_CASE("box: a 3D object output, a 1 x 1 x 1 box, its three sizes modulatable", "[node:box]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Box));
    CHECK(node.id == "box-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK_FALSE(model::Def(NodeType::Box).glows);
    CHECK(model::InputCount(node) == 3);
    CHECK(model::ParamsOf<BoxParams>(node) == BoxParams{1.f, 1.f, 1.f});
    CHECK(app::Ui(NodeType::Box).folder == app::AddFolder::Scene3D);
}

TEST_CASE("box: its sizes' ranges, and saved and read back", "[node:box]")
{
    CHECK(test::ParamErrors(NodeType::Box, [](model::Node& n) { model::ParamsOf<BoxParams>(n) = {0.01f, 100.f, 2.f}; }).empty());
    CHECK(test::ParamErrors(NodeType::Box, [](model::Node& n) { model::ParamsOf<BoxParams>(n) = {0.f, 1.f, 101.f}; }) ==
          std::vector<std::string>{"Box: width must be between 0.01 and 100.", "Box: depth must be between 0.01 and 100."});

    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Box, [](model::Node& n) { model::ParamsOf<BoxParams>(n) = {2.f, 0.5f, 3.f}; }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Box, {{"sizeY", 4}});
    CHECK(model::ParamsOf<BoxParams>(read) == BoxParams{1.f, 4.f, 1.f});
    CHECK(issues.empty());
}

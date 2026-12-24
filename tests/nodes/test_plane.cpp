// The Plane node: model/nodes/PlaneNode.cpp, app/nodes/PlaneNode.cpp. Its triangles: scene3d/test_meshes.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;
using model::PlaneParams;

namespace {

auto Errors(const PlaneParams& params) -> std::vector<std::string>
{
    return test::ParamErrors(
        NodeType::Plane, [&](model::Node& node) { model::ParamsOf<PlaneParams>(node) = params; });
}

} // namespace

TEST_CASE("plane: a 3D object output, a 10 x 10 sheet, all its settings modulatable",
          "[node:plane]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Plane));
    CHECK(node.id == "plane-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK_FALSE(model::Def(NodeType::Plane).glows);
    CHECK(model::InputCount(node) == 3);
    CHECK(model::ParamsOf<PlaneParams>(node) == PlaneParams{10.f, 10.f, 1.f});
    CHECK(app::Ui(NodeType::Plane).folder == app::AddFolder::Scene3D);
}

TEST_CASE("plane: its settings' ranges, and saved and read back", "[node:plane]")
{
    CHECK(Errors({0.01f, 1000.f, 128.f}).empty());
    CHECK(Errors({0.f, 2000.f, 0.f}) ==
          std::vector<std::string>{"Plane: width must be between 0.01 and 1000.",
                                   "Plane: depth must be between 0.01 and 1000.",
                                   "Plane: divisions must be between 1 and 128."});

    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Plane, [](model::Node& node) {
        model::ParamsOf<PlaneParams>(node) = {2.5f, 12.f, 8.f};
    });
    CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));

    const auto [read, issues] = test::ReadNode(NodeType::Plane, {{"sizeZ", 4}});
    CHECK(model::ParamsOf<PlaneParams>(read) == PlaneParams{10.f, 4.f, 1.f});
    CHECK(issues.empty());
}

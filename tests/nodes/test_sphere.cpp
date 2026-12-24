// The Sphere node: model/nodes/SphereNode.cpp, app/nodes/SphereNode.cpp. Its triangles: scene3d/test_meshes.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;
using model::SphereParams;

namespace {

auto Errors(const SphereParams& params) -> std::vector<std::string>
{
    return test::ParamErrors(
        NodeType::Sphere, [&](model::Node& node) { model::ParamsOf<SphereParams>(node) = params; });
}

} // namespace

TEST_CASE("sphere: a 3D object output, a ball of radius 1, all its settings modulatable",
          "[node:sphere]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Sphere));
    CHECK(node.id == "sphere-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK_FALSE(model::Def(NodeType::Sphere).glows);
    CHECK(model::InputCount(node) == 2);
    CHECK(model::ParamsOf<SphereParams>(node) == SphereParams{1.f, 48.f});
    CHECK(app::Ui(NodeType::Sphere).folder == app::AddFolder::Scene3D);
}

TEST_CASE("sphere: its settings' ranges, and saved and read back", "[node:sphere]")
{
    CHECK(Errors({0.01f, 128.f}).empty());
    CHECK(Errors({0.f, 2.f}) ==
          std::vector<std::string>{"Sphere: radius must be between 0.01 and 100.",
                                   "Sphere: detail must be between 3 and 128."});

    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Sphere, [](model::Node& node) {
        model::ParamsOf<SphereParams>(node) = {2.5f, 12.f};
    });
    CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));

    const auto [read, issues] = test::ReadNode(NodeType::Sphere, {{"radius", 4}});
    CHECK(model::ParamsOf<SphereParams>(read) == SphereParams{4.f, 48.f});
    CHECK(issues.empty());
}

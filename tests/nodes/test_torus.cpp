// The Torus node: model/nodes/TorusNode.cpp, app/nodes/TorusNode.cpp. Its triangles: scene3d/test_meshes.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;
using model::TorusParams;

namespace {

auto Errors(const TorusParams& params) -> std::vector<std::string>
{
    return test::ParamErrors(
        NodeType::Torus, [&](model::Node& node) { model::ParamsOf<TorusParams>(node) = params; });
}

} // namespace

TEST_CASE("torus: a 3D object output, a ring of radius 1, all its settings modulatable",
          "[node:torus]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Torus));
    CHECK(node.id == "torus-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK_FALSE(model::Def(NodeType::Torus).glows);
    CHECK(model::InputCount(node) == 3);
    CHECK(model::ParamsOf<TorusParams>(node) == TorusParams{1.f, 0.3f, 64.f});
    CHECK(app::Ui(NodeType::Torus).folder == app::AddFolder::Scene3D);
}

TEST_CASE("torus: its settings' ranges, and saved and read back", "[node:torus]")
{
    CHECK(Errors({0.01f, 100.f, 3.f}).empty());
    CHECK(Errors({0.f, 101.f, 129.f}) ==
          std::vector<std::string>{"Torus: ring radius must be between 0.01 and 100.",
                                   "Torus: tube radius must be between 0.01 and 100.",
                                   "Torus: detail must be between 3 and 128."});

    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Torus, [](model::Node& node) {
        model::ParamsOf<TorusParams>(node) = {2.5f, 0.5f, 12.f};
    });
    CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));

    const auto [read, issues] = test::ReadNode(NodeType::Torus, {{"tubeRadius", 0.5}});
    CHECK(model::ParamsOf<TorusParams>(read) == TorusParams{1.f, 0.5f, 64.f});
    CHECK(issues.empty());
}

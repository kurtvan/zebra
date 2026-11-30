// The Terrain node: model/nodes/TerrainNode.cpp, app/nodes/TerrainNode.cpp. Its shader: tests/scene3d/.

#include "nodes/NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"

using namespace gv;
using model::NodeType;
using model::TerrainParams;

TEST_CASE("terrain: a 3D output, no inputs but its four sliders' modulation inputs", "[node:terrain]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Terrain));
    CHECK(node.id == "terrain-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::InputCount(node) == 4);
    for (int input = 0; input < 4; ++input)
        CHECK(model::InputKind(node, input) == model::PortKind::Number);
    CHECK(model::ParamsOf<TerrainParams>(node) == TerrainParams{0.5f, 0.5f, 1.0f, 0.0f});
    std::vector<std::string> labels;
    for (const auto& param : model::ParamsFor(node))
        labels.emplace_back(param.label);
    CHECK(labels == std::vector<std::string>{"Height", "Roughness", "Scale", "Seed"});
    CHECK(app::Ui(NodeType::Terrain).folder == app::AddFolder::Scene3D);
    CHECK(std::string(app::AddFolderName(app::AddFolder::Scene3D)) == "3D");
}

TEST_CASE("terrain: its settings' ranges", "[node:terrain]")
{
    auto set = [](TerrainParams params) { return [=](model::Node& node) { model::ParamsOf<TerrainParams>(node) = params; }; };
    CHECK(test::ParamErrors(NodeType::Terrain, set({0.f, 1.f, 0.25f, 99.f})).empty());
    CHECK(test::ParamErrors(NodeType::Terrain, set({1.5f, -0.1f, 5.f, 100.f})) ==
          std::vector<std::string>{"Terrain: height must be between 0 and 1.", "Terrain: roughness must be between 0 and 1.",
                                   "Terrain: scale must be between 0.25 and 4.", "Terrain: seed must be between 0 and 99."});
}

TEST_CASE("terrain: saved and read back", "[node:terrain]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Terrain, [](model::Node& n) { model::ParamsOf<TerrainParams>(n) = {0.8f, 0.2f, 2.f, 7.f}; }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Terrain, {{"seed", 12}});
    CHECK(model::ParamsOf<TerrainParams>(read) == TerrainParams{0.5f, 0.5f, 1.f, 12.f});
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::Terrain, {{"height", "tall"}}).second.size() == 1);
}

// The Octaves node: model/nodes/OctavesNode.cpp, app/nodes/OctavesNode.cpp. Its maths: field/test_field_noise.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;
using model::OctavesParams;

TEST_CASE("octaves: one field input and a field output, its settings as params", "[node:octaves]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Octaves);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Noise), id, 0));
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    const auto& node = scene.Node(id);
    CHECK(model::Label(node) == "Octaves");
    CHECK(model::InputKind(node, 0) == model::PortKind::Field);
    CHECK(model::OutputKind(node) == model::PortKind::Field);
    std::vector<std::string> names;
    for (const auto& param : model::ParamsFor(node))
        names.emplace_back(param.name);
    CHECK(names == std::vector<std::string>{"count", "scaleStep", "gain", "first"});
    CHECK(app::Ui(NodeType::Octaves).folder == app::AddFolder::Fields);
}

TEST_CASE("octaves: saved and read back; its ranges", "[node:octaves]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Octaves, [](model::Node& n) {
        n.params = OctavesParams{.count = 3.5f, .scaleStep = 2.2f, .gain = 0.6f, .first = 1.f};
    }));
    CHECK(test::RoundTrip(node) == node);
    CHECK(test::ParamErrors(NodeType::Octaves, [](model::Node& n) { model::ParamsOf<OctavesParams>(n).gain = 2.f; }) ==
          std::vector<std::string>{"Octaves: gain must be between 0 and 1."});
}

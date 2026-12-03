// The Noise node: model/nodes/NoiseNode.cpp, app/nodes/NoiseNode.cpp. Its maths: field/test_field_noise.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;
using model::NoiseKind;
using model::NoiseParams;

TEST_CASE("noise: a field output with no inputs, named after its kind, in the Fields folder", "[node:noise]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Noise));
    CHECK(node.id == "noise-1");
    CHECK(model::Label(node) == "Gradient noise");
    CHECK(model::OutputKind(node) == model::PortKind::Field);
    CHECK(model::InputCount(node) == 2); // only its settings' pins
    model::ParamsOf<NoiseParams>(node) = {.kind = NoiseKind::Value, .threeD = true};
    CHECK(model::Label(node) == "Value noise 3D");
    CHECK(app::Ui(NodeType::Noise).folder == app::AddFolder::Fields);
    CHECK(app::Ui(NodeType::Noise).addItems.size() == 2);
}

TEST_CASE("noise: its kind, 3D, scale and seed are saved and read back; bad ones are reported", "[node:noise]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Noise, [](model::Node& n) {
        n.params = NoiseParams{.kind = NoiseKind::Value, .threeD = true, .scale = 2.5f, .seed = 42.f};
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Noise, {{"kind", "pink"}});
    CHECK(model::ParamsOf<NoiseParams>(read).kind == NoiseKind::Gradient);
    CHECK(issues.size() == 1);
    CHECK(test::ParamErrors(NodeType::Noise, [](model::Node& n) { model::ParamsOf<NoiseParams>(n).seed = -1.f; }) ==
          std::vector<std::string>{"Gradient noise: seed must be between 0 and 9999."});
}

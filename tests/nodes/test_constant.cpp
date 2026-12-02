// The Constant node: model/nodes/ConstantNode.cpp, app/nodes/ConstantNode.cpp. Its maths: test_field_compiler.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::ConstantParams;
using model::NodeType;

TEST_CASE("constant: a field output; its value is a param a Number wire sets outright", "[node:constant]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Constant);
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, id, model::ParamInput(scene.Node(id), 0)));
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
    const auto& node = scene.Node(id);
    CHECK(model::OutputKind(node) == model::PortKind::Field);
    CHECK(model::ParamsOf<ConstantParams>(node).value == 1.f);
    CHECK(model::ParamsOf<ConstantParams>(model::ModulatedNode(scene.Graph(), node, {{lfo, 0.25f}})).value == 0.25f);
    CHECK(app::Ui(NodeType::Constant).folder == app::AddFolder::Fields);
}

TEST_CASE("constant: its range, and saved and read back", "[node:constant]")
{
    CHECK(test::ParamErrors(NodeType::Constant, [](model::Node& n) { model::ParamsOf<ConstantParams>(n).value = 11.f; }) ==
          std::vector<std::string>{"Constant: value must be between -10 and 10."});
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Constant, [](model::Node& n) { model::ParamsOf<ConstantParams>(n).value = -2.5f; }));
    CHECK(test::RoundTrip(node) == node);
}

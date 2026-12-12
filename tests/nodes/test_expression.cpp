// The Expression node: model/nodes/ExpressionNode.cpp, app/nodes/ExpressionNode.cpp. Its formula:
// field/test_field_expression.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::ExpressionParams;
using model::NodeType;

TEST_CASE("expression: three field inputs and a field output, their numbers as params",
          "[node:expression]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Expression));
    CHECK(node.id == "expression-1");
    CHECK(model::Label(node) == "Expression");
    CHECK(model::OutputKind(node) == model::PortKind::Field);
    for (int i = 0; i < 3; ++i)
        CHECK(model::InputKind(node, i) == model::PortKind::Field);
    CHECK(model::InputKind(node, 3) == model::PortKind::Number); // a's number
    std::vector<std::string> names;
    for (const auto& param : model::ParamsFor(node))
        names.emplace_back(param.name);
    CHECK(names == std::vector<std::string>{"a", "b", "c"});
    CHECK(app::Ui(NodeType::Expression).folder == app::AddFolder::Fields);
    CHECK(test::Messages(model::ValidateGraph(scene.Graph())).empty());
}

TEST_CASE("expression: a wire into a field input hides its number", "[node:expression]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Expression);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Noise), id, 1));
    model::FollowWires(scene.Graph());
    CHECK(model::ParamsOf<ExpressionParams>(scene.Node(id)).wiredFields == 0b010);
}

TEST_CASE("expression: its formula is saved and read back; a very long one is refused",
          "[node:expression]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Expression, [](model::Node& n) {
        n.params = ExpressionParams{.formula = "sin(x * a) + \"quoted\" b",
                                    .a = 1.5f,
                                    .b = -2.f,
                                    .c = 0.25f};
    }));
    CHECK(test::RoundTrip(node) == node);

    CHECK(test::ParamErrors(NodeType::Expression, [](model::Node& n) {
              model::ParamsOf<ExpressionParams>(n).formula = std::string(401, 'x');
          }) == std::vector<std::string>{"Expression: the formula is too long."});
}

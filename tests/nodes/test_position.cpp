// The Position node: model/nodes/PositionNode.cpp, app/nodes/PositionNode.cpp. Its maths: test_field_compiler.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::Axis;
using model::NodeType;
using model::PositionParams;

TEST_CASE("position: a field output with no inputs, named after its axis, in the Fields folder", "[node:position]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Position, [](model::Node& n) { model::ParamsOf<PositionParams>(n).axis = Axis::Z; }));
    CHECK(node.id == "position-1");
    CHECK(model::Label(node) == "Position z");
    CHECK(model::OutputKind(node) == model::PortKind::Field);
    CHECK(model::InputCount(node) == 0);
    CHECK(app::Ui(NodeType::Position).folder == app::AddFolder::Fields);
    CHECK(app::Ui(NodeType::Position).addItems.size() == 3);
}

TEST_CASE("position: its axis is saved and read back; an unknown one is reported", "[node:position]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Position, [](model::Node& n) { model::ParamsOf<PositionParams>(n).axis = Axis::Y; }));
    CHECK(test::RoundTrip(node) == node);
    CHECK(model::ParamsOf<PositionParams>(test::ReadNode(NodeType::Position, {{"axis", "z"}}).first).axis == Axis::Z);
    const auto [read, issues] = test::ReadNode(NodeType::Position, {{"axis", "w"}});
    CHECK(model::ParamsOf<PositionParams>(read).axis == Axis::X);
    CHECK(issues.size() == 1);
    CHECK(test::ParamErrors(NodeType::Position, [](model::Node& n) { model::ParamsOf<PositionParams>(n).axis = static_cast<Axis>(5); }) ==
          std::vector<std::string>{"Position: it's x, y or z."});
}

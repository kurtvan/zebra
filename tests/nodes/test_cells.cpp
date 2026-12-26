// The Cells node: model/nodes/CellsNode.cpp, app/nodes/CellsNode.cpp. Its maths:
// field/test_field_cells.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"

using namespace gv;
using model::CellsOutput;
using model::CellsParams;
using model::NodeType;

TEST_CASE("cells: four field outputs, and every slider wireable; its name says when it's 3D",
          "[node:cells]")
{
    test::NodeScene scene;
    auto& cells = scene.Node(scene.Add(NodeType::Cells));
    CHECK(app::Ui(NodeType::Cells).folder == app::AddFolder::Fields);

    CHECK(model::Outputs(cells).size() == 4);
    for (int output = 0; output < 4; ++output)
        CHECK(model::OutputKind(cells, output) == model::PortKind::Field);
    CHECK(model::OutputIndex(cells, "to edge") == static_cast<int>(CellsOutput::ToEdge));
    CHECK(model::OutputIndex(cells, "random 2") == static_cast<int>(CellsOutput::Random2));

    REQUIRE(model::ParamsFor(cells).size() == 3);
    for (int param = 0; param < 3; ++param)
        CHECK(model::InputKind(cells, model::ParamInput(cells, param)) == model::PortKind::Number);

    CHECK(model::Label(cells) == "Cells");
    model::ParamsOf<CellsParams>(cells).threeD = true;
    CHECK(model::Label(cells) == "Cells 3D");
}

TEST_CASE("cells: saved and read back; its ranges", "[node:cells]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Cells));
    node.params = CellsParams{.threeD = true, .cellSize = 0.4f, .jitter = 0.7f, .seed = 12.f};
    CHECK(test::RoundTrip(node) == node);

    CHECK(test::ParamErrors(NodeType::Cells, [](model::Node& n) {
              model::ParamsOf<CellsParams>(n).cellSize = 0.f;
          }) == std::vector<std::string>{"Cells: cell size must be between 0.01 and 10."});
}

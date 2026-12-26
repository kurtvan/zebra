// The distance shape node: model/nodes/FieldDistanceNode.cpp, app/nodes/FieldDistanceNode.cpp. One
// node type, FieldDistance, does each shape. Their maths: field/test_field_distance.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/nodes/AddMenu.hpp"
#include "model/nodes/FieldDistanceNode.hpp"

using namespace gv;
using model::DistanceShape;
using model::FieldDistanceParams;
using model::NodeType;

namespace {

auto AddShape(test::NodeScene& scene, DistanceShape shape) -> std::string
{
    return scene.Add(NodeType::FieldDistance, [shape](model::Node& node) {
        node.params = model::FieldDistanceDefaults(shape);
    });
}

} // namespace

TEST_CASE("distance shape: each shape's settings, all of them wireable", "[node:field_distance]")
{
    test::NodeScene scene;
    const auto& box = scene.Node(AddShape(scene, DistanceShape::Box));
    CHECK(model::OutputKind(box) == model::PortKind::Field);
    CHECK(model::ParamsFor(box).size() == 7);
    for (int input = 0; input < 7; ++input)
        CHECK(model::InputKind(box, input) == model::PortKind::Number);
}

TEST_CASE("distance shape: a new one is as big as the 3D object of its name",
          "[node:field_distance]")
{
    const FieldDistanceParams box = model::FieldDistanceDefaults(DistanceShape::Box);
    CHECK(model::BoxParams{box.sizeX, box.sizeY, box.sizeZ} == model::BoxParams{});
    CHECK(box.rounding == 0.f);
    CHECK(FieldDistanceParams{}.radius == model::SphereParams{}.radius);
}

TEST_CASE("distance shape: in Shapes, inside the Add menu's Fields", "[node:field_distance]")
{
    const app::NodeUi& ui = app::Ui(NodeType::FieldDistance);
    CHECK(std::string(app::AddFolderName(ui.folder)) == "Shapes");
    CHECK(app::ParentAddFolder(ui.folder) == app::AddFolder::Fields);
    CHECK_FALSE(app::ParentAddFolder(app::AddFolder::Fields));
    for (const app::AddItem& item : ui.addItems)
    {
        model::Node node{.type = ui.type};
        item.configure(node);
        CHECK(model::Label(node) == item.label);
    }
}

TEST_CASE("distance shape: saved and read back, with its shape; its ranges",
          "[node:field_distance]")
{
    test::NodeScene scene;
    for (int shape = 0; shape <= static_cast<int>(DistanceShape::Plane); ++shape)
    {
        auto& node = scene.Node(AddShape(scene, static_cast<DistanceShape>(shape)));
        for (const auto& param : model::ParamsFor(node))
            param.set(node, param, 0.5f);
        CHECK(test::RoundTrip(node) == node);
    }

    CHECK(test::ParamErrors(NodeType::FieldDistance, [](model::Node& n) {
              n.params = model::FieldDistanceDefaults(DistanceShape::Sphere);
              model::ParamsOf<FieldDistanceParams>(n).radius = 0.f;
          }) == std::vector<std::string>{"Sphere distance: radius must be between 0.01 and 100."});
}

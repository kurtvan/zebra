// The Light node: model/nodes/LightNode.cpp, app/nodes/LightNode.cpp. Into a Camera: test_camera.cpp; what it
// lights: tests/scene3d/test_scene3d.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::LightKind;
using model::LightParams;
using model::NodeType;

TEST_CASE("light: a 3D object output that glows; a white sun by default, its direction or position shown by kind", "[node:light]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Light);
    const auto& node = scene.Node(id);
    CHECK(node.id == "light-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::Def(NodeType::Light).glows); // a 3D object that gives off light
    CHECK(model::Label(node) == "Sun light");
    CHECK(model::InputCount(node) == 9); // every setting but the kind is modulatable
    CHECK(model::ParamsOf<LightParams>(node) == LightParams{});

    std::vector<std::string> shown;
    for (const auto& param : model::ParamsFor(node))
    {
        if (param.visible == nullptr || param.visible(node))
            shown.emplace_back(param.name);
    }
    CHECK(shown == std::vector<std::string>{"red", "green", "blue", "brightness", "turn", "tilt"});
    model::ParamsOf<LightParams>(scene.Node(id)).kind = LightKind::Point;
    CHECK(model::Label(scene.Node(id)) == "Point light");
    CHECK_FALSE(model::ParamsFor(node)[4].visible(node)); // turn: a sun's
    CHECK(test::ControlById(NodeType::Light, "##kind").get(node) == 1.0);

    // The Add menu offers both kinds.
    const auto& items = app::Ui(NodeType::Light).addItems;
    REQUIRE(items.size() == 2);
    model::Node point = node;
    point.params = LightParams{};
    items[1].configure(point);
    CHECK(model::ParamsOf<LightParams>(point).kind == LightKind::Point);
}

TEST_CASE("light: its settings' ranges, and saved and read back", "[node:light]")
{
    CHECK(test::ParamErrors(NodeType::Light, [](model::Node& n) { model::ParamsOf<LightParams>(n).brightness = 11.f; }) ==
          std::vector<std::string>{"Sun light: brightness must be between 0 and 10."});

    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Light, [](model::Node& n) {
        model::ParamsOf<LightParams>(n) = {LightKind::Point, 1.f, 0.5f, 0.2f, 3.f, 10.f, 20.f, -4.f, 6.f, 2.f};
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Light, {{"kind", "point"}, {"positionY", 8}});
    CHECK(model::ParamsOf<LightParams>(read).kind == LightKind::Point);
    CHECK(model::ParamsOf<LightParams>(read).y == 8.f);
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::Light, {{"kind", "moon"}}).second.size() == 1);
}

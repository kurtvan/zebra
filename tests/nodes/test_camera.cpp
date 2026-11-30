// The Camera node: model/nodes/CameraNode.cpp, app/nodes/CameraNode.cpp. Into a 3D View: test_view3d.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::CameraParams;
using model::NodeType;

TEST_CASE("camera: a 3D output, no inputs but its six sliders' modulation inputs", "[node:camera]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Camera));
    CHECK(node.id == "camera-1");
    CHECK(model::OutputKind(node) == model::PortKind::Scene3D);
    CHECK(model::InputCount(node) == 6);
    CHECK(model::ParamsOf<CameraParams>(node) == CameraParams{0.4f, 0.5f, 0.3f, 0.f, 0.f, 40.f});
    std::vector<std::string> labels;
    for (const auto& param : model::ParamsFor(node))
        labels.emplace_back(param.label);
    CHECK(labels == std::vector<std::string>{"Travel speed", "Sway", "Height above ground", "Look up", "Look right", "Field of view"});
    CHECK(app::Ui(NodeType::Camera).folder == app::AddFolder::Scene3D);
}

TEST_CASE("camera: its settings' ranges", "[node:camera]")
{
    auto set = [](CameraParams params) { return [=](model::Node& node) { model::ParamsOf<CameraParams>(node) = params; }; };
    CHECK(test::ParamErrors(NodeType::Camera, set({1.f, 0.f, 1.f, -45.f, 90.f, 120.f})).empty());
    CHECK(test::ParamErrors(NodeType::Camera, set({2.f, 0.5f, 0.3f, 60.f, 0.f, 10.f})) ==
          std::vector<std::string>{"Camera: Travel speed must be between 0 and 1.", "Camera: Look up must be between -45 and 45.",
                                   "Camera: Field of view must be between 20 and 120."});
}

TEST_CASE("camera: saved and read back", "[node:camera]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Camera, [](model::Node& n) { model::ParamsOf<CameraParams>(n) = {0.9f, 0.1f, 0.7f, -10.f, 30.f, 75.f}; }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Camera, {{"fieldOfView", 90}, {"yaw", -20}});
    CHECK(model::ParamsOf<CameraParams>(read) == CameraParams{0.4f, 0.5f, 0.3f, 0.f, -20.f, 90.f});
    CHECK(issues.empty());
}

// The Camera node and the 3D wire: model/nodes/CameraNode.cpp, app/nodes/CameraNode.cpp, app/WireLook.hpp. What
// it sees: tests/scene3d/test_scene3d.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/WireLook.hpp"
#include "app/nodes/AddMenu.hpp"
#include "model/PerformanceJson.hpp"

using namespace gv;
using model::CameraLightInput;
using model::CameraParams;
using model::CameraShapeInput;
using model::NodeType;

namespace {

auto WireErrors(test::NodeScene& scene, const std::string& from, const std::string& to, int input) -> std::vector<std::string>
{
    return test::Messages(model::ConnectErrors(scene.Graph(), from, to, input));
}

} // namespace

TEST_CASE("camera: a Picture output, a free Shape and Light input, at half resolution", "[node:camera]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Camera);
    const auto& node = scene.Node(id);
    CHECK(node.id == "camera-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 2 + 10); // a shape, a light, then its sliders' modulation inputs
    CHECK(model::InputKind(node, CameraShapeInput(0)) == model::PortKind::Scene3D);
    CHECK_FALSE(model::TakesLight(node, CameraShapeInput(0)));
    CHECK(model::TakesLight(node, CameraLightInput(0)));
    CHECK(model::ParamsOf<CameraParams>(node) == CameraParams{});
    CHECK(model::ParamsOf<CameraParams>(node).resolution == model::IsfResolution::Half);
    CHECK(test::ControlById(NodeType::Camera, "##resolution").get(node) == 1.0); // ½
    CHECK(app::Ui(NodeType::Camera).folder == app::AddFolder::Scene3D);
    CHECK(std::string(app::AddFolderName(app::AddFolder::Scene3D)) == "3D");

    test::FakeNodeContext context(scene);
    const auto rows = app::NodeInputs(node, context);
    REQUIRE(rows.size() == 2);
    CHECK(rows[0].label == "Shape 1");
    CHECK(rows[1].label == "Light 1");
}

TEST_CASE("camera: takes any number of shapes and lights, always with a free one of each", "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, camera, model::ParamInput(scene.Node(camera), 6))); // travel speed
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, CameraShapeInput(0)));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, CameraShapeInput(1)));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, CameraLightInput(2)));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    CHECK(model::ValidateGraph(scene.Graph()).empty());
    CHECK(model::ParamsOf<CameraParams>(scene.Node(camera)).slots == 4);
    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(scene.Node(camera), context).size() == 8);
    // The speed's wire followed its slider past the new inputs.
    CHECK(scene.Graph().WireInto(camera, model::ParamInput(scene.Node(camera), 6))->fromNode == lfo);

    // Saved and opened again, wires and all.
    scene.Node(camera).x = 40.f;
    model::ParamsOf<CameraParams>(scene.Node(camera)).resolution = model::IsfResolution::Quarter;
    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());

    model::Disconnect(scene.Graph(), camera, CameraLightInput(2));
    CHECK(model::ParamsOf<CameraParams>(scene.Node(camera)).slots == 3);
}

TEST_CASE("camera: 3D wires take shapes or lights, and keep out of other inputs, in plain words", "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string box = scene.Add(NodeType::Box);
    const std::string light = scene.Add(NodeType::Light);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string envelope = scene.Add(NodeType::Envelope);
    const std::string opacity = scene.Add(NodeType::Opacity);

    CHECK(WireErrors(scene, box, camera, CameraShapeInput(0)).empty());
    CHECK(WireErrors(scene, light, camera, CameraLightInput(0)).empty());
    CHECK(WireErrors(scene, camera, "viewport", 0).empty());

    CHECK(WireErrors(scene, light, camera, CameraShapeInput(0)) == std::vector<std::string>{"Camera: this input takes a shape, not a light."});
    CHECK(WireErrors(scene, box, camera, CameraLightInput(0)) == std::vector<std::string>{"Camera: this input takes a light, not a shape."});
    CHECK(WireErrors(scene, video, camera, CameraShapeInput(0)) == std::vector<std::string>{"Camera: this input takes a shape, not a picture."});
    CHECK(WireErrors(scene, lfo, camera, CameraLightInput(0)) == std::vector<std::string>{"Camera: this input takes a light, not a number."});

    CHECK(WireErrors(scene, box, "viewport", 0) == std::vector<std::string>{"Viewport: this input takes a picture, not a shape."});
    CHECK(WireErrors(scene, light, opacity, model::ParamInput(scene.Node(opacity), 0)) ==
          std::vector<std::string>{"Opacity: this input takes a number (from an LFO or an Envelope), not a light."});
    CHECK(WireErrors(scene, box, envelope, 0) == std::vector<std::string>{"Envelope: this input takes audio (from Audio In or a Band), not a shape."});
    CHECK(WireErrors(scene, lfo, box, model::ParamInput(scene.Node(box), 0)).empty()); // numbers move 3D sliders
}

TEST_CASE("camera: 3D wires are purple, a colour of their own", "[node:camera]")
{
    const ImVec4 purple = app::WireColor(model::PortKind::Scene3D);
    for (auto other : {model::PortKind::Picture, model::PortKind::Number, model::PortKind::Audio})
    {
        const ImVec4 colour = app::WireColor(other);
        CHECK((colour.x != purple.x || colour.y != purple.y || colour.z != purple.z));
    }
    CHECK(purple.z > purple.x);
    CHECK(purple.x > purple.y);
}

TEST_CASE("camera: its settings' ranges, and saved and read back", "[node:camera]")
{
    CHECK(test::ParamErrors(NodeType::Camera, [](model::Node& n) {
              auto& params = model::ParamsOf<CameraParams>(n);
              params.tilt = 90.f;
              params.fieldOfView = 10.f;
          }) == std::vector<std::string>{"Camera: tilt must be between -89 and 89.", "Camera: field of view must be between 20 and 120."});

    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Camera, [](model::Node& n) {
        auto& params = model::ParamsOf<CameraParams>(n);
        params = {1.f, 2.f, 3.f, 45.f, -10.f, 90.f, 4.f, 0.1f, 0.2f, 0.3f, model::IsfResolution::Full};
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Camera, {{"fieldOfView", 90}, {"resolution", "quarter"}});
    CHECK(model::ParamsOf<CameraParams>(read).fieldOfView == 90.f);
    CHECK(model::ParamsOf<CameraParams>(read).resolution == model::IsfResolution::Quarter);
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::Camera, {{"resolution", "tiny"}}).second.size() == 1);
}

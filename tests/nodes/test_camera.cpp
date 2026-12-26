// The Camera node and the 3D wire: model/nodes/CameraNode.cpp, app/nodes/CameraNode.cpp, app/WireLook.hpp. What
// it sees: tests/scene3d/test_scene3d.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/WireLook.hpp"
#include "app/nodes/AddMenu.hpp"
#include "model/PerformanceJson.hpp"

using namespace gv;
using model::CameraParams;
using model::NodeType;

namespace {

auto WireErrors(test::NodeScene& scene, const std::string& from, const std::string& to, int input) -> std::vector<std::string>
{
    return test::Messages(model::ConnectErrors(scene.Graph(), from, to, input));
}

} // namespace

TEST_CASE("camera: a Picture output, one free Objects input, at half resolution", "[node:camera]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Camera);
    const auto& node = scene.Node(id);
    CHECK(node.id == "camera-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 1 + 17); // a free object, then its sliders' modulation inputs
    CHECK(model::InputKind(node, 0) == model::PortKind::Scene3D);
    CHECK(model::ParamsOf<CameraParams>(node) == CameraParams{});
    CHECK(model::ParamsOf<CameraParams>(node).resolution == model::IsfResolution::Half);
    CHECK(test::ControlById(NodeType::Camera, "##resolution").get(node) == 1.0); // ½
    CHECK(app::Ui(NodeType::Camera).folder == app::AddFolder::Scene3D);
    CHECK(std::string(app::AddFolderName(app::AddFolder::Scene3D)) == "3D");

    test::FakeNodeContext context(scene);
    const auto rows = app::NodeInputs(node, context);
    REQUIRE(rows.size() == 3);
    CHECK(rows[0].label == "Object 1");
    CHECK(rows[1].label == "Look at");
    CHECK(rows[2].label == "Ride on");
}

TEST_CASE("camera: takes any number of 3D objects, lights among them, in any order, always with a free one", "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, camera, model::ParamInput(scene.Node(camera), 6))); // travel speed
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, 0));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, 1));
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, 2));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    CHECK(model::ValidateGraph(scene.Graph()).empty());
    CHECK(model::ParamsOf<CameraParams>(scene.Node(camera)).slots == 4);
    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(scene.Node(camera), context).size() == 6); // and Look at and Ride on
    // The speed's wire followed its slider past the new inputs.
    CHECK(scene.Graph().WireInto(camera, model::ParamInput(scene.Node(camera), 6))->fromNode == lfo);

    // Saved and opened again, wires and all.
    scene.Node(camera).x = 40.f;
    model::ParamsOf<CameraParams>(scene.Node(camera)).resolution = model::IsfResolution::Quarter;
    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());

    model::Disconnect(scene.Graph(), camera, 2);
    CHECK(model::ParamsOf<CameraParams>(scene.Node(camera)).slots == 3);
}

TEST_CASE("camera: 3D objects, lights too, go into any of its inputs, and keep out of other kinds of input, in plain words", "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string box = scene.Add(NodeType::Box);
    const std::string light = scene.Add(NodeType::Light);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string envelope = scene.Add(NodeType::Envelope);
    const std::string opacity = scene.Add(NodeType::Opacity);

    CHECK(WireErrors(scene, box, camera, 0).empty());
    CHECK(WireErrors(scene, light, camera, 0).empty());
    CHECK(WireErrors(scene, camera, "viewport", 0).empty());

    const std::string takes = "Camera: this input takes a 3D object (a Box, a Light), not ";
    CHECK(WireErrors(scene, video, camera, 0) == std::vector<std::string>{takes + "a picture."});
    CHECK(WireErrors(scene, lfo, camera, 0) == std::vector<std::string>{takes + "a number."});

    CHECK(WireErrors(scene, box, "viewport", 0) == std::vector<std::string>{"Viewport: this input takes a picture, not a 3D object."});
    CHECK(WireErrors(scene, light, opacity, model::ParamInput(scene.Node(opacity), 0)) ==
          std::vector<std::string>{"Opacity: this input takes a number (from an LFO or an Envelope), not a 3D object."});
    CHECK(WireErrors(scene, box, envelope, 0) == std::vector<std::string>{"Envelope: this input takes audio (from Audio In or a Band), not a 3D object."});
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
        params = {1.f, 2.f, 3.f, 45.f, -10.f, 90.f, 4.f, 0.1f, 0.2f, 0.3f};
        params.fog = 0.1f;
        params.shadowSteps = 10.f;
        params.shadowSoftness = 0.5f;
        params.maxSteps = 300.f;
        params.maxDistance = 50.f;
        params.resolution = model::IsfResolution::Full;
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Camera, {{"fieldOfView", 90}, {"resolution", "quarter"}});
    CHECK(model::ParamsOf<CameraParams>(read).fieldOfView == 90.f);
    CHECK(model::ParamsOf<CameraParams>(read).resolution == model::IsfResolution::Quarter);
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::Camera, {{"resolution", "tiny"}}).second.size() == 1);
}

TEST_CASE("camera: more than 8 lights, and it says the rest are ignored", "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Box), camera, 0));
    test::FakeNodeContext context(scene);
    const auto& note = test::ControlById(NodeType::Camera, "##lights");
    for (int i = 1; i <= model::kMaxCameraLights; ++i)
        REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, i));
    CHECK(note.text(scene.Node(camera), context).empty()); // 8 lights, a box: all drawn

    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, model::kMaxCameraLights + 1));
    CHECK(note.text(scene.Node(camera), context) == "Lights after the 8th are ignored: 1 of the 9 wired in doesn't light anything.");
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Light), camera, model::kMaxCameraLights + 2));
    CHECK(note.text(scene.Node(camera), context) == "Lights after the 8th are ignored: 2 of the 10 wired in don't light anything.");
    CHECK(note.warning);
}

TEST_CASE("camera: more than 16 objects made from fields, and it says how many it draws",
          "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    test::FakeNodeContext context(scene);
    const auto& note = test::ControlById(NodeType::Camera, "##fieldObjects");
    const std::string noise = scene.Add(NodeType::Noise);
    for (int i = 0; i < model::kMaxCameraFieldObjects; ++i)
    {
        const std::string shape = scene.Add(NodeType::FieldShape);
        REQUIRE(model::Connect(scene.Graph(), noise, shape, 0));
        REQUIRE(model::Connect(scene.Graph(), shape, camera, i));
    }
    const std::string oneMore = scene.Add(NodeType::FieldShape);
    REQUIRE(model::Connect(scene.Graph(), oneMore, camera, model::kMaxCameraFieldObjects));
    CHECK(note.text(scene.Node(camera), context).empty()); // with no field, the last isn't one yet

    REQUIRE(model::Connect(scene.Graph(), noise, oneMore, 0));
    CHECK(note.text(scene.Node(camera), context) ==
          "It draws the first 16 objects made from fields; 17 are wired in.");
    CHECK(note.warning);
}

TEST_CASE("camera: Look at has its own input, and says when it steers or has nowhere to look",
          "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    test::FakeNodeContext context(scene);
    const auto inputs = app::NodeInputs(scene.Node(camera), context);
    REQUIRE(inputs.size() == 3);
    CHECK(inputs[1].label == "Look at");
    CHECK(inputs[2].label == "Ride on");
    CHECK(std::string(model::InputHelp(scene.Node(camera), inputs[1].input)).find("middle") !=
          std::string::npos);

    const auto& steering = test::ControlById(NodeType::Camera, "##lookAt");
    const auto& nowhere = test::ControlById(NodeType::Camera, "##nowhereToLook");
    CHECK(steering.text(scene.Node(camera), context).empty());

    const std::string ground = scene.Add(NodeType::FieldGround);
    REQUIRE(model::Connect(scene.Graph(), ground, camera, model::kCameraLookAtInput));
    CHECK(steering.text(scene.Node(camera), context).empty());
    CHECK_FALSE(nowhere.text(scene.Node(camera), context).empty());

    const std::string box = scene.Add(NodeType::Box);
    REQUIRE(model::Connect(scene.Graph(), box, camera, model::kCameraLookAtInput));
    CHECK_FALSE(steering.text(scene.Node(camera), context).empty());
    CHECK(nowhere.text(scene.Node(camera), context).empty());
}

TEST_CASE("camera: Ride on says how to move off the object, and when it has nothing to ride",
          "[node:camera]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    test::FakeNodeContext context(scene);
    const std::string help = model::InputHelp(scene.Node(camera), model::kCameraRideOnInput);
    CHECK(help.find("move the camera with Y or Z") != std::string::npos);

    const auto& nothing = test::ControlById(NodeType::Camera, "##nothingToRide");
    CHECK(nothing.text(scene.Node(camera), context).empty());

    const std::string ground = scene.Add(NodeType::FieldGround);
    REQUIRE(model::Connect(scene.Graph(), ground, camera, model::kCameraRideOnInput));
    CHECK_FALSE(nothing.text(scene.Node(camera), context).empty());

    const std::string box = scene.Add(NodeType::Box);
    REQUIRE(model::Connect(scene.Graph(), box, camera, model::kCameraRideOnInput));
    CHECK(nothing.text(scene.Node(camera), context).empty());
}

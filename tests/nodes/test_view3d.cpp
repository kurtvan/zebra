// The 3D View node and the 3D wire: model/nodes/View3dNode.cpp, app/nodes/View3dNode.cpp, app/WireLook.hpp. Its
// shader: tests/scene3d/test_scene3d_shader.cpp.

#include "nodes/NodeTestKit.hpp"

#include "app/WireLook.hpp"
#include "model/PerformanceJson.hpp"

using namespace gv;
using model::NodeType;
using model::View3dParams;

namespace {

constexpr int kShape = static_cast<int>(model::View3dInput::Shape);
constexpr int kCamera = static_cast<int>(model::View3dInput::Camera);

auto WireErrors(test::NodeScene& scene, const std::string& from, const std::string& to, int input) -> std::vector<std::string>
{
    return test::Messages(model::ConnectErrors(scene.Graph(), from, to, input));
}

} // namespace

TEST_CASE("3d view: a Picture output, Shape and Camera inputs carrying 3D; endless, at half resolution", "[node:view3d]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::View3d));
    CHECK(node.id == "view3d-1");
    CHECK(model::Label(node) == "3D View");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 2);
    CHECK(model::InputKind(node, kShape) == model::PortKind::Scene3D);
    CHECK(model::InputKind(node, kCamera) == model::PortKind::Scene3D);
    CHECK(model::ParamsOf<View3dParams>(node) == View3dParams{0, model::IsfResolution::Half});

    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(node, context) ==
          std::vector<app::InputSpec>{{kShape, {}, model::PortKind::Scene3D, "Shape", false, "The shape it shows: a Terrain."},
                                      {kCamera, {}, model::PortKind::Scene3D, "Camera", false,
                                       "The Camera it looks through. Nothing wired: a Camera with its default settings."}});
    CHECK(test::ControlById(NodeType::View3d, "##loop").options.size() == std::size(model::kView3dLoopBars));
    CHECK(test::ControlById(NodeType::View3d, "##resolution").get(node) == 1.0); // ½
    CHECK(app::Ui(NodeType::View3d).folder == app::AddFolder::Scene3D);
}

TEST_CASE("3d view: 3D wires are purple, a colour of their own", "[node:view3d]")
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

TEST_CASE("3d view: a Terrain into its Shape and a Camera into its Camera, and the picture onto the viewport", "[node:view3d]")
{
    test::NodeScene scene;
    const std::string terrain = scene.Add(NodeType::Terrain);
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string view = scene.Add(NodeType::View3d);
    CHECK(WireErrors(scene, terrain, view, kShape).empty());
    CHECK(WireErrors(scene, camera, view, kCamera).empty());
    CHECK(WireErrors(scene, view, "viewport", 0).empty());
    REQUIRE(model::Connect(scene.Graph(), terrain, view, kShape));
    REQUIRE(model::Connect(scene.Graph(), camera, view, kCamera));
    REQUIRE(model::Connect(scene.Graph(), view, "viewport", 0));
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    // A camera into Shape, or a shape into Camera, is refused in plain words.
    CHECK(WireErrors(scene, camera, view, kShape) == std::vector<std::string>{"3D View: its Shape input takes a shape (a Terrain), not a camera."});
    CHECK(WireErrors(scene, terrain, view, kCamera) == std::vector<std::string>{"3D View: its Camera input takes a Camera, not a shape."});

    // Saved and opened again, wires and all; the inputs are saved by name.
    scene.Node(view).params = View3dParams{8, model::IsfResolution::Quarter};
    const std::string text = model::SerializePerformance(scene.performance);
    CHECK(text.find("\"camera\"") != std::string::npos);
    const auto loaded = model::ParsePerformance(text);
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
}

TEST_CASE("3d view: 3D wires only join 3D ports; pictures, numbers and audio stay out", "[node:view3d]")
{
    test::NodeScene scene;
    const std::string terrain = scene.Add(NodeType::Terrain);
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string view = scene.Add(NodeType::View3d);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string audio = scene.Add(NodeType::AudioIn);
    const std::string envelope = scene.Add(NodeType::Envelope);
    const std::string opacity = scene.Add(NodeType::Opacity);

    const std::string notPicture = "3D View: this input takes 3D (from Terrain or a Camera), not ";
    CHECK(WireErrors(scene, video, view, kShape) == std::vector<std::string>{notPicture + "a picture."});
    CHECK(WireErrors(scene, lfo, view, kCamera) == std::vector<std::string>{notPicture + "a number."});
    CHECK(WireErrors(scene, audio, view, kShape) == std::vector<std::string>{notPicture + "audio."});
    CHECK(WireErrors(scene, view, view, kShape) == std::vector<std::string>{notPicture + "a picture.", "This would make a loop."});

    CHECK(WireErrors(scene, terrain, "viewport", 0) == std::vector<std::string>{"Viewport: this input takes a picture, not a 3D shape or camera."});
    CHECK(WireErrors(scene, camera, opacity, model::ParamInput(scene.Node(opacity), 0)) ==
          std::vector<std::string>{"Opacity: this input takes a number (from an LFO or an Envelope), not a 3D shape or camera."});
    CHECK(WireErrors(scene, terrain, envelope, 0) == std::vector<std::string>{"Envelope: this input takes audio (from Audio In or a Band), not a 3D shape or camera."});
    // Numbers still move a 3D node's sliders.
    CHECK(WireErrors(scene, lfo, terrain, model::ParamInput(scene.Node(terrain), 0)).empty());
}

TEST_CASE("3d view: its settings' ranges, and saved and read back", "[node:view3d]")
{
    CHECK(test::ParamErrors(NodeType::View3d, [](model::Node& n) { n.params = View3dParams{16, model::IsfResolution::Full}; }).empty());
    CHECK(test::ParamErrors(NodeType::View3d, [](model::Node& n) { n.params = View3dParams{3, model::IsfResolution::Half}; }) ==
          std::vector<std::string>{"3D View: it loops every 1, 2, 4, 8 or 16 bars, or never."});

    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::View3d, [](model::Node& n) { n.params = View3dParams{4, model::IsfResolution::Full}; }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::View3d, {{"loopBars", 2}});
    CHECK(model::ParamsOf<View3dParams>(read) == View3dParams{2, model::IsfResolution::Half});
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::View3d, {{"resolution", "tiny"}}).second.size() == 1);
}

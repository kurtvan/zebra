// A Camera as a picture source: into the Viewport, a preset input or effects, and moved by Number wires.

#include "engine/RenderPlan.hpp"
#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::NodeType;

TEST_CASE("camera plan: a Camera on the Viewport starts a picture of what it sees", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string box = scene.Add(NodeType::Box);
    const std::string contrast = scene.Add(NodeType::Contrast);
    REQUIRE(model::Connect(scene.Graph(), box, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), camera, contrast, 0));
    REQUIRE(model::Connect(scene.Graph(), contrast, "viewport", 0));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    const auto program = engine::CompileProgram(scene.Graph());
    REQUIRE(program.ShowsPicture());
    CHECK(program.sourceNode.empty()); // it needs no video
    const auto& steps = program.picture->steps;
    REQUIRE(steps.size() == 2); // the effects after it are a step of their own
    REQUIRE(steps[0].camera);
    CHECK(steps[0].camera->node == camera);
    CHECK(steps[0].camera->divisor == 2); // ½ to start with
    CHECK(steps[0].camera->scene == scene3d::SceneOf(scene.Graph(), scene.Node(camera)));
    CHECK(engine::StartsPicture(steps));
    CHECK_FALSE(engine::HasModulations(steps));
}

TEST_CASE("camera plan: a Camera into a preset beside a video feeds it", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string preset = scene.Add(NodeType::MilkdropPreset, [](model::Node& n) { model::ParamsOf<model::MilkdropPresetParams>(n).path = "a.milk"; });
    REQUIRE(model::Connect(scene.Graph(), camera, preset, static_cast<int>(model::PresetLayer::Feedback)));
    REQUIRE(model::Connect(scene.Graph(), video, preset, static_cast<int>(model::PresetLayer::OnTop)));
    REQUIRE(model::Connect(scene.Graph(), preset, "viewport", 0));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty()); // a Camera isn't a second video

    const auto inputs = engine::CompileProgram(scene.Graph()).steps.at(0).inputs;
    CHECK(inputs.at(0).feed == engine::Feed::Video);
    CHECK(inputs.at(0).video.at(0).camera);
}

TEST_CASE("camera plan: Number wires into the Camera or its objects move what it sees each frame", "[scene3d]")
{
    test::NodeScene scene;
    const std::string camera = scene.Add(NodeType::Camera);
    const std::string box = scene.Add(NodeType::Box);
    const std::string light = scene.Add(NodeType::Light);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string wave = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), box, camera, 0));
    REQUIRE(model::Connect(scene.Graph(), light, camera, 1));
    REQUIRE(model::Connect(scene.Graph(), camera, "viewport", 0));
    REQUIRE(model::Connect(scene.Graph(), lfo, camera, model::ParamInput(scene.Node(camera), model::ParamIndex(scene.Node(camera), "turn"))));
    REQUIRE(model::Connect(scene.Graph(), wave, light,
                           model::ParamInput(scene.Node(light), model::ParamIndex(scene.Node(light), "brightness"))));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());

    // What it keeps is enough: the same scene as from the whole graph.
    const auto part = scene3d::CameraGraph(scene.Graph(), scene.Node(camera));
    CHECK(part.nodes.size() == 5);
    const model::SignalValues signals{{lfo, 1.f}, {wave, 0.f}};
    CHECK(scene3d::SceneOf(part, *part.Find(camera), signals) == scene3d::SceneOf(scene.Graph(), scene.Node(camera), signals));

    const auto steps = engine::CompileProgram(scene.Graph()).picture->steps;
    REQUIRE(steps[0].camera);
    CHECK(steps[0].camera->modulated);
    CHECK(engine::HasModulations(steps));
    const auto moved = engine::Modulated(steps, signals);
    CHECK(moved[0].camera->scene == scene3d::SceneOf(scene.Graph(), scene.Node(camera), signals));
    CHECK(moved[0].camera->scene.camera.turn > steps[0].camera->scene.camera.turn);
    CHECK(moved[0].camera->scene.lights[0].colour[0] < steps[0].camera->scene.lights[0].colour[0]);
}

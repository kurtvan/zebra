// The pictures on a Camera's objects (CameraStep::images): each a path of its own, drawn before the
// Camera, once however many Materials show it.

#include "engine/PictureSources.hpp"
#include "engine/MaterialPictures.hpp"
#include "engine/RenderPlan.hpp"
#include "nodes/NodeTestKit.hpp"

using namespace gv;
using engine::Feed;
using model::NodeType;

namespace {

/// A Camera on the viewport looking at what a test paints.
struct PaintedScene {
    PaintedScene()
    {
        camera = scene.Add(NodeType::Camera);
        Connect(camera, "viewport", 0);
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
    }

    /// Paints `object` with the picture of `picture`; returns the Material.
    auto Paint(const std::string& object, const std::string& picture) -> std::string
    {
        const std::string material = scene.Add(NodeType::Material);
        Connect(object, material, model::kMaterialObjectInput);
        Connect(picture, material, model::kMaterialPictureInput);
        return material;
    }

    /// Shows a new Box painted with `picture` to the Camera, in its input `input`.
    void ShowBoxWith(const std::string& picture, int input = 0)
    {
        Connect(Paint(scene.Add(NodeType::Box), picture), camera, input);
    }

    auto Preset(const std::string& path) -> std::string
    {
        return scene.Add(NodeType::MilkdropPreset, [&](model::Node& node) {
            model::ParamsOf<model::MilkdropPresetParams>(node).path = path;
        });
    }

    auto Compile() -> engine::RenderProgram
    {
        REQUIRE(model::ValidateGraph(scene.Graph()).empty());
        return engine::CompileProgram(scene.Graph());
    }

    test::NodeScene scene;
    std::string camera;
};

/// The step of the Camera on the viewport.
auto CameraOf(const engine::RenderProgram& program) -> const engine::CameraStep&
{
    REQUIRE(program.picture);
    REQUIRE(program.picture->steps.size() == 1);
    REQUIRE(program.picture->steps[0].camera);
    return *program.picture->steps[0].camera;
}

} // namespace

TEST_CASE("material plan: a video through an effect goes on a shape before its Camera draws",
          "[scene3d]")
{
    PaintedScene patch;
    const std::string video = patch.scene.Add(NodeType::VideoSource);
    const std::string contrast = patch.scene.Add(NodeType::Contrast);
    patch.Connect(video, contrast, 0);
    patch.ShowBoxWith(contrast);

    const auto program = patch.Compile();
    CHECK(program.sourceNode == video);
    const auto& camera = CameraOf(program);
    CHECK(camera.scene.objects.at(0).material.picture == contrast);
    REQUIRE(camera.images.size() == 1);
    CHECK(camera.images[0].input == contrast);
    CHECK(camera.images[0].feed == Feed::Video);
    REQUIRE(camera.images[0].steps.size() == 1);
    CHECK(camera.images[0].steps[0].effectNodes == std::vector<std::string>{contrast});

    // Every node on the way has a picture of its own to preview.
    const auto sources = engine::PictureSourcesOf(program, patch.scene.Graph(), {});
    for (const std::string& node : {video, contrast, patch.camera})
        CHECK(sources.at(node) == node);
}

TEST_CASE("material plan: a preset on a shape is rendered first, and its frame feeds the Camera",
          "[scene3d]")
{
    PaintedScene patch;
    const std::string preset = patch.Preset("/a.milk");
    patch.ShowBoxWith(preset);

    const auto program = patch.Compile();
    REQUIRE(program.steps.size() == 1);
    CHECK(program.steps[0].presetNode == preset);
    CHECK(CameraOf(program).images.at(0).feed == Feed::Step);
    CHECK(CameraOf(program).images.at(0).step == 0);
}

TEST_CASE("material plan: one picture on several shapes is one path; one nobody sees is none",
          "[scene3d]")
{
    PaintedScene patch;
    const std::string shown = patch.scene.Add(NodeType::Image);
    const std::string hidden = patch.scene.Add(NodeType::Image);
    patch.ShowBoxWith(shown, 0);
    patch.ShowBoxWith(shown, 1);

    // The outer Material's picture is on nothing: the inner one is nearer.
    const std::string inner = patch.Paint(patch.scene.Add(NodeType::Box), shown);
    patch.Connect(patch.Paint(inner, hidden), patch.camera, 2);

    const auto program = patch.Compile();
    CHECK(CameraOf(program).scene.objects.size() == 3);
    REQUIRE(CameraOf(program).images.size() == 1);
    CHECK(CameraOf(program).images[0].input == shown);
}

TEST_CASE("material plan: a Camera's picture on a shape another Camera sees, but never its own",
          "[scene3d]")
{
    PaintedScene patch;
    const std::string inner = patch.scene.Add(NodeType::Camera);
    patch.Connect(patch.scene.Add(NodeType::Sphere), inner, 0);
    patch.ShowBoxWith(inner);

    const auto program = patch.Compile();
    const auto& images = CameraOf(program).images;
    REQUIRE(images.size() == 1);
    REQUIRE(images[0].steps.size() == 1);
    REQUIRE(images[0].steps[0].camera);
    CHECK(images[0].steps[0].camera->node == inner);

    const std::string material = patch.Paint(patch.scene.Add(NodeType::Box), inner);
    CHECK(test::Messages(model::ConnectErrors(patch.scene.Graph(), material, inner, 1)) ==
          std::vector<std::string>{"This would make a loop."});
}

TEST_CASE("material plan: an unfinished picture leaves the shape its colour", "[scene3d]")
{
    PaintedScene patch;
    patch.ShowBoxWith(patch.scene.Add(NodeType::Contrast));
    CHECK(CameraOf(patch.Compile()).images.at(0).feed == Feed::Nothing);
}

TEST_CASE("material plan: Number wires move the offset, and the effects on the picture's way",
          "[scene3d]")
{
    PaintedScene patch;
    const std::string opacity = patch.scene.Add(NodeType::Opacity);
    const std::string lfo = patch.scene.Add(NodeType::Lfo);
    patch.Connect(patch.scene.Add(NodeType::VideoSource), opacity, 0);
    const std::string material = patch.Paint(patch.scene.Add(NodeType::Box), opacity);
    patch.Connect(material, patch.camera, 0);

    const int offset = model::ParamIndex(patch.scene.Node(material), "offsetX");
    patch.Connect(lfo, material, model::ParamInput(patch.scene.Node(material), offset));
    patch.Connect(lfo, opacity, model::ParamInput(patch.scene.Node(opacity), 0));

    const auto steps = patch.Compile().picture->steps;
    REQUIRE(engine::HasModulations(steps));
    const auto moved = engine::Modulated(steps, {{lfo, 0.f}});
    CHECK(moved[0].camera->scene.objects[0].material.offset[0] == -1.f);
    CHECK(moved[0].camera->images[0].steps[0].effects[0].a <
          steps[0].camera->images[0].steps[0].effects[0].a);
}

TEST_CASE("material plan: a switcher's fade shows on a shape, both of its sides", "[scene3d]")
{
    PaintedScene patch;
    const std::string from = patch.scene.Add(NodeType::VideoSource);
    const std::string to = patch.scene.Add(NodeType::VideoSource);
    const std::string switcher = patch.scene.Add(NodeType::Switcher);
    patch.Connect(from, switcher, 0);
    patch.Connect(to, switcher, 1);
    patch.ShowBoxWith(switcher);

    const engine::SwitcherSelection fading{{switcher, {1, 0}}};
    const auto program = engine::CompileProgram(patch.scene.Graph(), fading);
    CHECK(program.sourceNode == to);
    CHECK(program.outgoingNode == from);

    const auto& images = CameraOf(program).images;
    REQUIRE(images.size() == 1);
    CHECK(images[0].input == switcher);
    REQUIRE(images[0].steps.at(0).blend);
    CHECK(images[0].steps[0].blend->isFade);
    CHECK(images[0].steps[0].blend->images.at(0).readsOutgoing);
    CHECK(images[0].steps[0].blend->images.at(1).source == to);
}

TEST_CASE("material plan: the same path has one number wherever it's shown, another path its own",
          "[scene3d]")
{
    const engine::ImageBranch scene{.input = "video-1", .feed = engine::Feed::Video};
    engine::ImageBranch outgoing = scene; // the same node, reading the video a fade leaves
    outgoing.readsOutgoing = true;

    engine::ImageBranch monitor{.input = "camera-1", .feed = engine::Feed::Video};
    monitor.steps = {{.camera = engine::CameraStep{.node = "camera-1", .images = {scene}}}};

    engine::RenderProgram program;
    program.after = {
        {.camera = engine::CameraStep{.node = "camera-2", .images = {monitor, outgoing}}},
        {.camera = engine::CameraStep{.node = "camera-3", .images = {scene, monitor}}}};
    engine::NumberMaterialPictures(program);

    const auto& first = program.after[0].camera->images;
    const auto& second = program.after[1].camera->images;
    CHECK(first[0].steps[0].camera->images[0].materialPicture == second[0].materialPicture);
    CHECK(first[0].materialPicture == second[1].materialPicture);
    CHECK(first[1].materialPicture != second[0].materialPicture);
    CHECK(first[1].materialPicture != first[0].materialPicture);
    CHECK(second[0].materialPicture != second[1].materialPicture);
}

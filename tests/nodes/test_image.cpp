// The Image node: model/nodes/ImageNode.cpp, app/nodes/ImageNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"

using namespace gv;
using model::ImageParams;
using model::NodeType;

namespace {

auto Params(const model::Node& node) -> const ImageParams&
{
    return model::ParamsOf<ImageParams>(node);
}

/// A scene with an Image of /p/beach.jpg wired to the viewport.
struct ImageScene {
    ImageScene()
    {
        id = scene.Add(NodeType::Image, [](model::Node& n) {
            model::ParamsOf<ImageParams>(n).path = "/p/beach.jpg";
        });
        model::Connect(scene.Graph(), id, "viewport", 0);
    }
    test::NodeScene scene;
    std::string id;
};

} // namespace

TEST_CASE("image: no inputs, a Picture output, no file yet and Fill", "[node:image]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Image));
    CHECK(node.id == "image-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 0);
    CHECK(Params(node).path.empty());
    CHECK(Params(node).fit == model::VideoFit::Fill);
    CHECK(model::MakesOwnPicture(node));
}

TEST_CASE("image: feeds presets, effects, switchers and the viewport", "[node:image]")
{
    test::NodeScene scene;
    const std::string image = scene.Add(NodeType::Image);
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    CHECK(model::ConnectErrors(scene.Graph(), image, preset,
                               static_cast<int>(model::PresetLayer::OnTop))
              .empty());
    CHECK(model::ConnectErrors(scene.Graph(), image, scene.Add(NodeType::Contrast), 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), image, scene.Add(NodeType::Switcher), 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), image, "viewport", 0).empty());
}

TEST_CASE("image: saved with its file and fit, and read back; no file is a warning", "[node:image]")
{
    ImageScene image;
    auto& node = image.scene.Node(image.id);
    for (const auto fit : {model::VideoFit::Fill, model::VideoFit::Fit, model::VideoFit::Stretch})
    {
        model::ParamsOf<ImageParams>(node).fit = fit;
        CHECK(test::RoundTrip(node) == node);
    }

    const auto loaded =
        model::ParsePerformance(model::SerializePerformance(image.scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == image.scene.Graph());
    CHECK(model::ImageFilesOf(image.scene.Graph()) ==
          std::vector<std::filesystem::path>{"/p/beach.jpg"});

    auto [badFit, issues] =
        test::ReadNode(NodeType::Image, {{"path", "/p/a.png"}, {"fit", "zoom"}});
    CHECK(issues.size() == 1);

    std::vector<model::ShowProblem> problems;
    model::Def(NodeType::Image)
        .checkInShow(image.scene.performance, image.scene.Node(image.scene.Add(NodeType::Image)),
                     problems);
    CHECK(problems == std::vector<model::ShowProblem>{{false, "no image chosen"}});
}

TEST_CASE("image: on the viewport, the picture is its file, fitted, with no video", "[node:image]")
{
    ImageScene image;
    model::ParamsOf<ImageParams>(image.scene.Node(image.id)).fit = model::VideoFit::Fit;
    const auto program = engine::CompileProgram(image.scene.Graph());
    CHECK(program.ShowsPicture());
    CHECK(program.sourceNode.empty());
    REQUIRE(program.picture->steps.size() == 1);
    CHECK(program.picture->steps[0].image ==
          engine::ImageStep{image.id, "/p/beach.jpg", model::VideoFit::Fit});
    CHECK(engine::StartsPicture(program.picture->steps));

    // Through an effect: the effect is a pass of its own after the image.
    const std::string contrast = image.scene.Add(NodeType::Contrast);
    model::Connect(image.scene.Graph(), image.id, contrast, 0);
    model::Connect(image.scene.Graph(), contrast, "viewport", 0);
    const auto steps = engine::CompileProgram(image.scene.Graph()).picture->steps;
    REQUIRE(steps.size() == 2);
    CHECK(steps[0].image.has_value());
    CHECK(steps[1].effects.size() == 1);
}

TEST_CASE("image: titled by its file; its dot says whether it's chosen, found and readable",
          "[node:image]")
{
    ImageScene image;
    test::FakeNodeContext context(image.scene);
    auto status = [&](const std::string& id) {
        return app::NodeStatusOf(image.scene.Node(id), context);
    };
    const std::string empty = image.scene.Add(NodeType::Image);

    CHECK(app::NodeTitle(image.scene.Node(image.id), context) == "beach");
    CHECK(app::NodeTitle(image.scene.Node(empty), context) == "Image (none chosen)");
    CHECK(status(empty).state == app::NodeState::Empty);
    CHECK(status(image.id) == app::NodeStatus{app::NodeState::Missing, "File not found."});

    context.files.insert("/p/beach.jpg");
    CHECK(status(image.id).state == app::NodeState::Ready);

    context.nodeErrors[image.id] = "unknown image type";
    CHECK(status(image.id) ==
          app::NodeStatus{app::NodeState::Missing, "Can't show this image: unknown image type."});
}

TEST_CASE("image: the file list picks one of the show's images, or any file; Fit is one undo step",
          "[node:image]")
{
    ImageScene image;
    image.scene.Add(NodeType::Image,
                    [](model::Node& n) { model::ParamsOf<ImageParams>(n).path = "/p/sky.png"; });
    test::FakeNodeContext context(image.scene);
    context.files = {"/p/beach.jpg", "/p/sky.png"};
    const int list = test::IndexOf(NodeType::Image, test::ControlById(NodeType::Image, "##file"));
    test::HeadlessUi ui;

    ui.Frame(context, image.id, list);
    ui.Click(context, image.id, test::HeadlessUi::PopupRow(1), list);
    CHECK(Params(image.scene.Node(image.id)).path == "/p/sky.png");
    CHECK(context.LastEdit() == "Change Image");

    context.chosenFile = std::filesystem::path("/p/new.gif");
    ui.Frame(context, image.id, list);
    ui.Click(context, image.id, test::HeadlessUi::PopupLastRow(), list); // "Choose File..."
    CHECK(context.fileDialogs == std::vector<std::string>{"Choose an image"});
    CHECK(Params(image.scene.Node(image.id)).path == "/p/new.gif");

    const auto& fit = test::ControlById(NodeType::Image, "##fit");
    model::Node node = image.scene.Node(image.id);
    fit.set(node, 1);
    CHECK(Params(node).fit == model::VideoFit::Fit);
    CHECK(std::string(fit.undo) == "Change Image Fit");
}

TEST_CASE("image: the Add menu has one entry, in the Video folder", "[node:image]")
{
    const auto& ui = app::Ui(NodeType::Image);
    REQUIRE(ui.addItems.size() == 1);
    CHECK(std::string(ui.addItems[0].label) == "Image");
    CHECK(ui.folder == app::AddFolder::Video);
}

// The Video source node: model/nodes/VideoSourceNode.cpp, app/nodes/VideoSourceNode.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"

using namespace gv;
using model::NodeType;
using model::VideoSourceParams;
using model::VideoSourceType;

namespace {

auto Params(const model::Node& node) -> const VideoSourceParams&
{
    return model::ParamsOf<VideoSourceParams>(node);
}

/// A scene with a file source node playing /v/clip.mov.
struct VideoScene
{
    VideoScene()
    {
        id = scene.Add(NodeType::VideoSource, [](model::Node& n) { model::ParamsOf<VideoSourceParams>(n).source.path = "/v/clip.mov"; });
    }
    test::NodeScene scene;
    std::string id;
};

auto Syphon(std::string app, std::string server)
{
    return [=](model::Node& n) {
        auto& source = model::ParamsOf<VideoSourceParams>(n).source;
        source.type = VideoSourceType::Syphon;
        source.appName = app;
        source.serverName = server;
    };
}

} // namespace

TEST_CASE("video source: a Speed input, a video output; a looping file that restarts by default", "[node:video-source]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::VideoSource));
    CHECK(node.id == "video-1");
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK(model::InputCount(node) == 1);
    CHECK(model::InputKind(node, 0) == model::PortKind::Number);
    CHECK(std::string(model::ParamsFor(node)[0].name) == "speed");
    CHECK(Params(node).source.type == VideoSourceType::File);
    CHECK(Params(node).restartOnEnter);
    CHECK(Params(node).loop);
    CHECK(Params(node).source.startSeconds == 0.0);
    CHECK(Params(node).speed == 1.0);
    CHECK(Params(node).source.fit == model::VideoFit::Fill);
    CHECK_FALSE(model::IsEffect(NodeType::VideoSource));
}

TEST_CASE("video source: speed is 0.1x to 4x and the start can't be negative", "[node:video-source]")
{
    VideoScene file;
    auto& node = file.scene.Node(file.id);
    CHECK(model::ValidateGraph(file.scene.Graph()).empty());
    model::ParamsOf<VideoSourceParams>(node).speed = 5.0;
    model::ParamsOf<VideoSourceParams>(node).source.startSeconds = -1.0;
    CHECK(test::Messages(model::ValidateGraph(file.scene.Graph())) ==
          std::vector<std::string>{"Video source: the speed must be between 0.1 and 4.", "Video source: the start can't be negative."});
}

TEST_CASE("video source: a Number wire moves the speed; nodes alike share a player", "[node:video-source]")
{
    VideoScene file;
    const std::string lfo = file.scene.Add(NodeType::Lfo, [](model::Node& n) { model::ParamsOf<model::LfoParams>(n).shape = model::LfoShape::Square; });
    model::Connect(file.scene.Graph(), lfo, file.id, model::ParamInput(file.scene.Node(file.id), 0));
    REQUIRE(model::ValidateGraph(file.scene.Graph()).empty());
    auto speedAt = [&](double beats) {
        const auto signals = model::EvaluateSignals(file.scene.Graph(), {beats, 0.0});
        return Params(model::ModulatedNode(file.scene.Graph(), file.scene.Node(file.id), signals)).speed;
    };
    CHECK(speedAt(0.25) > 1.0); // square high: faster
    CHECK(speedAt(0.75) < 1.0); // square low: slower
    CHECK(speedAt(0.75) >= model::kMinVideoSpeed);
    CHECK(Params(file.scene.Node(file.id)).speed == 1.0); // the slider stays put

    // The same file, start and fit share a player whatever the speed or name; a different file, start or fit doesn't.
    model::VideoSource other = Params(file.scene.Node(file.id)).source;
    other.name = "Opening loop";
    CHECK(model::PlayerKey(other) == model::PlayerKey(Params(file.scene.Node(file.id)).source));
    other.path = "/v/other.mov";
    CHECK(model::PlayerKey(other) != model::PlayerKey(Params(file.scene.Node(file.id)).source));
    other = Params(file.scene.Node(file.id)).source;
    other.startSeconds = 2.0;
    CHECK(model::PlayerKey(other) != model::PlayerKey(Params(file.scene.Node(file.id)).source));
    other = Params(file.scene.Node(file.id)).source;
    other.fit = model::VideoFit::Stretch;
    CHECK(model::PlayerKey(other) != model::PlayerKey(Params(file.scene.Node(file.id)).source));
}

TEST_CASE("video source: feeds presets, effects, switchers and the viewport", "[node:video-source]")
{
    test::NodeScene scene;
    const std::string video = scene.Add(NodeType::VideoSource);
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string switcher = scene.Add(NodeType::Switcher);
    CHECK(model::ConnectErrors(scene.Graph(), video, preset, static_cast<int>(model::PresetLayer::BeforeComposite)).empty());
    CHECK(model::ConnectErrors(scene.Graph(), video, scene.Add(NodeType::Contrast), 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), video, switcher, 0).empty());
    CHECK(model::ConnectErrors(scene.Graph(), video, "viewport", 0).empty());
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), preset, video, 1)) == std::vector<std::string>{"Video source has no input 2."});
    CHECK_FALSE(model::ConnectErrors(scene.Graph(), preset, video, 0).empty()); // its Speed takes a number
}

TEST_CASE("video source: saved with its source, start, speed, fit, restart and loop, and read back", "[node:video-source]")
{
    VideoScene file;
    auto& node = file.scene.Node(file.id);
    auto& params = model::ParamsOf<VideoSourceParams>(node);
    params.loop = false;
    params.source.startSeconds = 4.25;
    params.speed = 0.5;
    params.source.fit = model::VideoFit::Stretch;
    CHECK(test::RoundTrip(node) == node);
    params.source.name = "Opening loop";
    CHECK(test::RoundTrip(node) == node);
    for (const auto fit : {model::VideoFit::Fill, model::VideoFit::Fit})
    {
        params.source.fit = fit;
        CHECK(test::RoundTrip(node) == node);
    }
    auto [badFit, fitIssues] = test::ReadNode(NodeType::VideoSource, {{"source", {{"type", "file"}, {"video", "clip"}}}, {"fit", "zoom"}});
    REQUIRE(fitIssues.size() == 1);
    CHECK(fitIssues[0].path == "/node/fit");
    CHECK(Params(badFit).source.fit == model::VideoFit::Fill);

    test::NodeScene scene;
    auto& syphon = scene.Node(scene.Add(NodeType::VideoSource, Syphon("Resolume", "Out")));
    model::ParamsOf<VideoSourceParams>(syphon).restartOnEnter = false;
    CHECK(test::RoundTrip(syphon) == syphon);

    auto [unknown, issues] = test::ReadNode(NodeType::VideoSource, {{"source", {{"type", "ndi"}}}});
    REQUIRE(issues.size() == 1);
    CHECK(issues[0].path == "/node/source/type");
}

TEST_CASE("video source: a file source with no file is unfinished; Syphon needs nothing", "[node:video-source]")
{
    VideoScene file;
    auto problems = [&](const std::string& id) {
        std::vector<model::ShowProblem> found;
        model::Def(NodeType::VideoSource).checkInShow(file.scene.performance, file.scene.Node(id), found);
        return found;
    };
    CHECK(problems(file.id).empty());
    CHECK(problems(file.scene.Add(NodeType::VideoSource)) == std::vector<model::ShowProblem>{{false, "no video chosen"}});
    CHECK(problems(file.scene.Add(NodeType::VideoSource, Syphon("", ""))).empty());
}

TEST_CASE("video source: the plan plays its source", "[node:video-source]")
{
    test::NodeScene scene;
    const std::string preset = scene.Add(NodeType::MilkdropPreset);
    const std::string video = scene.Add(NodeType::VideoSource, Syphon("VDMX", ""));
    model::Connect(scene.Graph(), preset, "viewport", 0);
    model::Connect(scene.Graph(), video, preset, 0);
    const auto program = engine::CompileProgram(scene.Graph());
    const auto plan = engine::LanePlanOf(program, {});
    CHECK(program.MainVideoNode() == video);
    CHECK(program.videos.at(0).source.type == VideoSourceType::Syphon);
    CHECK(program.videos.at(0).source.appName == "VDMX");
    REQUIRE(plan.branches.size() == 1);
    CHECK(plan.branches[0].steps.empty());
}

TEST_CASE("video source: titled by its video or Syphon sender", "[node:video-source]")
{
    VideoScene file;
    test::FakeNodeContext context(file.scene);
    CHECK(app::NodeTitle(file.scene.Node(file.id), context) == "clip");
    model::ParamsOf<VideoSourceParams>(file.scene.Node(file.id)).source.name = "Opening loop";
    CHECK(app::NodeTitle(file.scene.Node(file.id), context) == "Opening loop");
    CHECK(app::NodeTitle(file.scene.Node(file.scene.Add(NodeType::VideoSource)), context) == "Video (none chosen)");
    CHECK(app::NodeTitle(file.scene.Node(file.scene.Add(NodeType::VideoSource, Syphon("", ""))), context) == "Syphon: Any sender");
    CHECK(app::NodeTitle(file.scene.Node(file.scene.Add(NodeType::VideoSource, Syphon("Resolume", "Out"))), context) == "Syphon: Resolume / Out");
}

TEST_CASE("video source: its dot says whether a video is chosen, found and playing", "[node:video-source]")
{
    VideoScene file;
    test::FakeNodeContext context(file.scene);
    auto state = [&](const std::string& id) { return app::NodeStatusOf(file.scene.Node(id), context).state; };
    context.files.insert("/v/clip.mov");

    CHECK(state(file.scene.Add(NodeType::VideoSource)) == app::NodeState::Empty);
    CHECK(state(file.id) == app::NodeState::Ready);
    context.live = true;
    // Live, but its video switcher passes another input: not on screen.
    CHECK(app::NodeStatusOf(file.scene.Node(file.id), context) ==
          app::NodeStatus{app::NodeState::Ready, "Not on screen now."});
    context.liveVideo = file.id;
    CHECK(state(file.id) == app::NodeState::Live);
    context.videoState = std::pair<bool, std::string>{false, "Video: opening"};
    CHECK(app::NodeStatusOf(file.scene.Node(file.id), context) == app::NodeStatus{app::NodeState::Waiting, "Video: opening"});
    context.videoState = std::pair<bool, std::string>{true, "Video: live"};
    CHECK(state(file.id) == app::NodeState::Live);
    context.files.clear();
    CHECK(app::NodeStatusOf(file.scene.Node(file.id), context) == app::NodeStatus{app::NodeState::Missing, "File not found: /v/clip.mov"});
}

TEST_CASE("video source: File shows the video list and Loop; Syphon shows the senders", "[node:video-source]")
{
    const auto& file = test::ControlById(NodeType::VideoSource, "##file");
    const auto& syphon = test::ControlById(NodeType::VideoSource, "##syphon");
    const auto& loop = test::ControlById(NodeType::VideoSource, "##loop");
    const auto& restart = test::ControlById(NodeType::VideoSource, "##restart");
    const auto& start = test::ControlById(NodeType::VideoSource, "##start");
    const auto& fit = test::ControlById(NodeType::VideoSource, "##fit");
    VideoScene scene;
    model::Node node = scene.scene.Node(scene.id);
    const model::ParamDef& speedParam = model::ParamsFor(node)[0];
    CHECK(file.visible(node));
    CHECK_FALSE(syphon.visible(node));
    CHECK(loop.visible(node));
    CHECK(start.visible(node));
    CHECK(fit.visible(node));
    CHECK(speedParam.visible(node));
    CHECK(restart.visible == nullptr);
    Syphon("", "")(node);
    CHECK_FALSE(file.visible(node));
    CHECK(syphon.visible(node));
    CHECK_FALSE(loop.visible(node)); // a stream doesn't end
    CHECK_FALSE(start.visible(node)); // nor has a start, a speed or a fit
    CHECK_FALSE(fit.visible(node));
    CHECK_FALSE(speedParam.visible(node));
}

TEST_CASE("video source: Start and Fit edit the node, one undo step each", "[node:video-source]")
{
    const auto& start = test::ControlById(NodeType::VideoSource, "##start");
    const auto& fit = test::ControlById(NodeType::VideoSource, "##fit");
    VideoScene scene;
    model::Node node = scene.scene.Node(scene.id);
    start.set(node, 12.5);
    CHECK(start.get(node) == 12.5);
    CHECK(Params(node).source.startSeconds == 12.5);
    CHECK(std::string(start.field) == "video-start"); // a drag is one step
    CHECK(fit.radio);
    CHECK(fit.options.size() == 3);
    CHECK(std::string(fit.options[1]) == "Fit");
    fit.set(node, 2);
    CHECK(Params(node).source.fit == model::VideoFit::Stretch);
    CHECK(fit.get(node) == 2);
    CHECK(std::string(fit.undo) == "Change Video Fit");
}

TEST_CASE("video source: choosing File or Syphon, and Loop, are one undo step each", "[node:video-source]")
{
    VideoScene scene;
    test::FakeNodeContext context(scene.scene);
    test::HeadlessUi ui;
    ui.Frame(context, scene.id);
    ui.Click(context, scene.id,
             test::HeadlessUi::Centre(context, "On: at the end it starts "
                                               "again.\n"
                                               "Off: it plays once and stops "
                                               "on its last picture."));
    CHECK_FALSE(Params(scene.scene.Node(scene.id)).loop);
    CHECK(context.LastEdit() == "Play Video Once");

    const auto& type = test::ControlById(NodeType::VideoSource, "##type");
    CHECK(type.radio);
    model::Node node = scene.scene.Node(scene.id);
    type.set(node, 1);
    CHECK(Params(node).source.type == VideoSourceType::Syphon);
    CHECK(Params(node).source.path == "/v/clip.mov"); // kept, for switching back
    CHECK(std::string(type.undo) == "Change Video Source");
}

TEST_CASE("video source: the video list picks one of the show's videos, or any file", "[node:video-source]")
{
    VideoScene scene;
    scene.scene.Add(NodeType::VideoSource, [](model::Node& n) { model::ParamsOf<VideoSourceParams>(n).source.path = "/v/other.mov"; });
    model::ParamsOf<VideoSourceParams>(scene.scene.Node(scene.id)).source.name = "Opening loop";
    test::FakeNodeContext context(scene.scene);
    test::HeadlessUi ui;
    ui.Frame(context, scene.id);
    ui.Click(context, scene.id, test::HeadlessUi::Centre(context, "/v/clip.mov"));
    const int list = test::IndexOf(NodeType::VideoSource, test::ControlById(NodeType::VideoSource, "##file"));
    REQUIRE(context.popups == std::vector<int>{list});

    ui.Frame(context, scene.id, list);
    ui.Click(context, scene.id, test::HeadlessUi::PopupRow(1), list);
    CHECK(Params(scene.scene.Node(scene.id)).source.path == "/v/other.mov");
    CHECK(Params(scene.scene.Node(scene.id)).source.name.empty()); // the name was the old video's
    CHECK(context.LastEdit() == "Change Video");

    context.chosenFile = std::filesystem::path("/v/new.mov");
    ui.Frame(context, scene.id, list);
    ui.Click(context, scene.id, test::HeadlessUi::PopupLastRow(), list); // "Choose File..."
    CHECK(context.fileDialogs == std::vector<std::string>{"Choose a video"});
    CHECK(Params(scene.scene.Node(scene.id)).source.path == "/v/new.mov");
    CHECK(context.LastEdit() == "Change Video");
}

TEST_CASE("video source: the Syphon list picks a sender, or any", "[node:video-source]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::VideoSource, Syphon("Old", "Gone"));
    test::FakeNodeContext context(scene);
    context.servers = {{"Resolume", "Out"}, {"VDMX", ""}};
    const int list = test::IndexOf(NodeType::VideoSource, test::ControlById(NodeType::VideoSource, "##syphon"));
    test::HeadlessUi ui;
    ui.Frame(context, id, list);
    ui.Click(context, id, test::HeadlessUi::PopupRow(1), list);
    CHECK(Params(scene.Node(id)).source.appName == "Resolume");
    CHECK(Params(scene.Node(id)).source.serverName == "Out");
    ui.Click(context, id, test::HeadlessUi::PopupRow(0), list);
    CHECK(Params(scene.Node(id)).source.appName.empty());
    CHECK(Params(scene.Node(id)).source.serverName.empty());
    CHECK(context.LastEdit() == "Change Syphon Server");
}

TEST_CASE("video source: the Add menu has a file and a Syphon entry", "[node:video-source]")
{
    const auto& items = app::Ui(NodeType::VideoSource).addItems;
    REQUIRE(items.size() == 2);
    CHECK(std::string(items[0].label) == "Video file");
    CHECK(items[0].configure == nullptr);
    CHECK(std::string(items[1].label) == "Syphon video");
    model::Node node;
    node.type = NodeType::VideoSource;
    node.params = model::DefaultParams(NodeType::VideoSource);
    items[1].configure(node);
    CHECK(Params(node).source.type == VideoSourceType::Syphon);
}

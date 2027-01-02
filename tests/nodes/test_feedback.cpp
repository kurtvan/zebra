// The Feedback node: model/nodes/FeedbackNode.cpp, app/nodes/FeedbackNode.cpp. The loops it allows,
// and how they compile. What it draws: tests/gl/test_feedback_gl.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/Arrange.hpp"
#include "model/Groups.hpp"
#include "model/WebExport.hpp"

using namespace gv;
using model::NodeType;
using Errors = std::vector<std::string>;

namespace {

const std::string kLoopMessage = "This would make a loop. Put a Feedback node in it: it gives the "
                                 "picture from one frame ago, so the loop can go round.";

/// A video blended over its own trail: Feedback -> Opacity -> Blend's A, and the Blend goes to the
/// viewport and back into the Feedback.
struct TrailScene {
    TrailScene()
    {
        Connect(feedback, opacity, 0);
        Connect(opacity, blend, 0);
        Connect(video, blend, 1);
        Connect(blend, "viewport", 0);
        Connect(blend, feedback, 0);
    }

    void Connect(const std::string& from, const std::string& to, int input)
    {
        REQUIRE(model::Connect(scene.Graph(), from, to, input));
    }

    test::NodeScene scene;
    std::string feedback = scene.Add(NodeType::Feedback);
    std::string opacity = scene.Add(NodeType::Opacity);
    std::string blend = scene.Add(NodeType::Blend);
    std::string video = scene.Add(NodeType::VideoSource, [](model::Node& node) {
        model::ParamsOf<model::VideoSourceParams>(node).source.path = "/trail.mp4";
    });
};

} // namespace

TEST_CASE("feedback: a picture in, a picture out, on the canvas too", "[node:feedback]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Feedback));
    CHECK(node.id == "feedback-1");
    CHECK(model::InputCount(node) == 1);
    CHECK(model::OutputKind(node) == model::PortKind::Picture);

    test::FakeNodeContext context(scene);
    CHECK(app::NodeInputs(node, context) ==
          std::vector<app::InputSpec>{{0, {}, model::PortKind::Picture, "Picture"}});
}

TEST_CASE("feedback: a loop through it is valid, and any other is refused", "[node:feedback]")
{
    TrailScene trail;
    model::Graph& graph = trail.scene.Graph();
    CHECK(model::ValidateGraph(graph).empty());
    CHECK(model::ArrangeLayered(graph, {}).size() == graph.nodes.size());

    // A second way round, past the Feedback.
    CHECK(test::Messages(model::ConnectErrors(graph, trail.blend, trail.opacity, 0)) ==
          Errors{kLoopMessage});

    // Its own picture, straight back in.
    CHECK(model::ConnectErrors(graph, trail.feedback, trail.feedback, 0).empty());
}

TEST_CASE("feedback: a loop that goes in and out of a group is valid", "[node:feedback]")
{
    TrailScene trail;
    model::Graph& graph = trail.scene.Graph();
    const auto flat = engine::CompileProgram(graph);
    REQUIRE_FALSE(model::GroupNodes(graph, {trail.feedback, trail.opacity}).empty());
    CHECK(model::HasGroups(graph));
    CHECK(model::ValidateGraph(graph).empty());
    CHECK(engine::CompileProgram(graph) == flat);
}

TEST_CASE("feedback: a show with a loop is saved and opened as it was", "[node:feedback]")
{
    TrailScene trail;
    const auto opened =
        model::ParsePerformance(model::SerializePerformance(trail.scene.performance));
    REQUIRE(opened.ok);
    CHECK(opened.performance.scenes.at(0).graph == trail.scene.Graph());
}

TEST_CASE("feedback: starts the picture, and what goes into it is kept", "[node:feedback]")
{
    TrailScene trail;
    const auto program = engine::CompileProgram(trail.scene.Graph());
    REQUIRE(program.errors.empty());
    REQUIRE(program.picture);

    const auto& steps = program.picture->steps;
    REQUIRE(steps.size() == 3);
    CHECK(steps[0].feedback == engine::FeedbackStep{trail.feedback});
    CHECK(steps[1].keepsAlpha); // or the picture would be solid again on every way round
    CHECK(steps[2].blend);
    CHECK(engine::StartsPicture(steps));

    REQUIRE(program.kept.size() == 1);
    CHECK(program.kept[0].input == trail.feedback);
    CHECK(program.kept[0].steps == steps);
    CHECK(engine::LanePlanOf(program, "scene").kept == program.kept);

    // The video plays when only the Feedback reads it, too.
    trail.Connect(trail.feedback, "viewport", 0);
    const auto later = engine::CompileProgram(trail.scene.Graph());
    CHECK(later.picture->steps.size() == 1);
    REQUIRE(later.videos.size() == 1);
    CHECK(later.videos[0].node == trail.video);

    // With nothing wired in, it never has a picture.
    model::Disconnect(trail.scene.Graph(), trail.feedback, 0);
    CHECK(engine::CompileProgram(trail.scene.Graph()).kept.empty());
}

TEST_CASE("feedback: presets can go round through it", "[node:feedback]")
{
    test::NodeScene scene;
    model::Graph& graph = scene.Graph();
    const std::string preset = scene.AddPreset();
    const std::string feedback = scene.Add(NodeType::Feedback);
    REQUIRE(model::Connect(graph, preset, "viewport", 0));
    REQUIRE(model::Connect(graph, preset, feedback, 0));
    REQUIRE(model::Connect(graph, feedback, preset, 0));
    CHECK(model::ValidateGraph(graph).empty());

    const auto program = engine::CompileProgram(graph);
    CHECK(program.errors.empty());
    CHECK(program.TopPresetNode() == preset);
    CHECK(program.steps.at(0).inputs.at(0).video.at(0).feedback);
    REQUIRE(program.kept.size() == 1);
    CHECK(program.kept[0].feed == engine::Feed::Step);
    CHECK(program.kept[0].step == 0);

    // Straight back into itself is still a loop.
    CHECK(test::Messages(model::ConnectErrors(graph, preset, preset, 0)) == Errors{kLoopMessage});
}

TEST_CASE("feedback: keeps the preset a switcher has on the viewport", "[node:feedback]")
{
    TrailScene trail;
    model::Graph& graph = trail.scene.Graph();
    const std::string switcher = trail.scene.Add(NodeType::Switcher);
    trail.Connect(trail.scene.AddPreset(), switcher, 0);
    trail.Connect(trail.scene.AddPreset(), switcher, 1);
    trail.Connect(switcher, trail.blend, 0);
    trail.Connect(trail.opacity, trail.blend, 1);
    REQUIRE(model::ValidateGraph(graph).empty());

    const auto program = engine::CompileProgram(graph, {{switcher, 1}});
    REQUIRE(program.kept.size() == 1);
    CHECK(program.kept[0].preset == program.TopPresetNode());
    CHECK(program.kept[0].steps == program.after);
}

TEST_CASE("feedback: the web player says that it can't draw it", "[node:feedback]")
{
    TrailScene trail;
    const auto plan = model::PlanSceneExportForWeb(trail.scene.performance, "scene");
    REQUIRE(plan);
    CHECK(plan->refusal.find("The web player can't draw: ") != std::string::npos);
    CHECK(plan->refusal.find("Feedback") != std::string::npos);
}

// The Push picture node: model/nodes/PushPictureNode.cpp, app/nodes/PushPictureNode.cpp, and its
// step of a render plan. What it draws: tests/gl/test_push_picture_gl.cpp.

#include "nodes/NodeTestKit.hpp"

#include "engine/RenderPlan.hpp"
#include "model/PerformanceJson.hpp"

using namespace gv;
using model::NodeType;
using model::PushEdges;
using model::PushPictureParams;

namespace {

auto Params(model::Node& node) -> PushPictureParams&
{
    return model::ParamsOf<PushPictureParams>(node);
}

/// A video through a Push picture into the viewport.
struct PushScene {
    PushScene()
    {
        id = scene.Add(NodeType::PushPicture);
        model::Connect(scene.Graph(), scene.Add(NodeType::VideoSource), id, 0);
        model::Connect(scene.Graph(), id, "viewport", 0);
    }

    /// A new node of `type`, wired into the Push picture's input `input`.
    auto Wire(NodeType type, int input) -> std::string
    {
        const std::string from = scene.Add(type);
        REQUIRE(model::Connect(scene.Graph(), from, id, input));
        return from;
    }

    auto InputOf(const std::string& node, const char* setting) -> int
    {
        const model::Node& found = scene.Node(node);
        return model::ParamInput(found, model::ParamIndex(found, setting));
    }

    auto Steps() -> std::vector<engine::VideoStep>
    {
        return engine::CompileProgram(scene.Graph()).picture->steps;
    }

    test::NodeScene scene;
    std::string id;
};

auto IsShown(const model::Node& node, const char* setting) -> bool
{
    const auto& param =
        model::ParamsFor(node)[static_cast<size_t>(model::ParamIndex(node, setting))];
    return param.visible == nullptr || param.visible(node);
}

} // namespace

TEST_CASE("push picture: a picture and two fields in, a picture out", "[node:push_picture]")
{
    PushScene push;
    const model::Node& node = push.scene.Node(push.id);
    CHECK(node.id == "push-1");
    CHECK(model::InputKind(node, 0) == model::PortKind::Picture);
    CHECK(model::InputKind(node, model::kPushSidewaysInput) == model::PortKind::Field);
    CHECK(model::InputKind(node, model::kPushUpInput) == model::PortKind::Field);
    CHECK(model::ParamInput(node, 0) == 3);
    CHECK(model::OutputKind(node) == model::PortKind::Picture);
    CHECK_FALSE(model::MakesOwnPicture(node));
    CHECK(app::Ui(NodeType::PushPicture).folder == app::AddFolder::Effects);
}

TEST_CASE("push picture: a field wired in hides the slider it stands in for", "[node:push_picture]")
{
    PushScene push;
    CHECK(IsShown(push.scene.Node(push.id), "sideways"));
    CHECK(IsShown(push.scene.Node(push.id), "up"));

    push.Wire(NodeType::Noise, model::kPushUpInput);
    CHECK(IsShown(push.scene.Node(push.id), "sideways"));
    CHECK_FALSE(IsShown(push.scene.Node(push.id), "up"));
}

TEST_CASE("push picture: saved with every setting and wire, and read back", "[node:push_picture]")
{
    PushScene push;
    push.Wire(NodeType::Noise, model::kPushSidewaysInput);
    auto& node = push.scene.Node(push.id);
    Params(node).up = -0.5f;
    Params(node).amount = 0.25f;
    Params(node).edges = PushEdges::SeeThrough;
    Params(node).block = 16;

    const auto loaded =
        model::ParsePerformance(model::SerializePerformance(push.scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == push.scene.Graph());

    auto [bad, issues] = test::ReadNode(NodeType::PushPicture, {{"edges", "torn"}});
    CHECK(issues.size() == 1);
    CHECK(Params(bad) == PushPictureParams{});
}

TEST_CASE("push picture: a setting out of its range is named", "[node:push_picture]")
{
    const auto errors = test::ParamErrors(NodeType::PushPicture, [](model::Node& node) {
        Params(node).up = 2.0f;
        Params(node).edges = static_cast<PushEdges>(9);
        Params(node).block = 5;
    });
    CHECK(errors ==
          std::vector<std::string>{"Push picture: up must be between -1 and 1.",
                                   "Push picture: it has edges Zebra doesn't know.",
                                   "Push picture: its blocks are 4, 8, 16, 32 or 64 pixels."});
}

TEST_CASE("push picture: a wire picks a size of block", "[node:push_picture]")
{
    PushScene push;
    const std::string lfo = push.Wire(NodeType::Lfo, push.InputOf(push.id, "blocks"));
    const auto blockAt = [&](float signal) {
        return engine::Modulated(push.Steps(), {{lfo, signal}})[0].push->settings.block;
    };
    CHECK(blockAt(0.0f) == 0);
    CHECK(blockAt(0.2f) == 4);
    CHECK(blockAt(1.0f) == 64);
}

TEST_CASE("push picture: a step of its own after the picture it pushes", "[node:push_picture]")
{
    PushScene push;
    const auto steps = push.Steps();
    REQUIRE(steps.size() == 1);
    REQUIRE(steps[0].push);
    CHECK(steps[0].push->node == push.id);
    CHECK_FALSE(steps[0].push->sideways);
    CHECK_FALSE(engine::StartsPicture(steps));
    CHECK_FALSE(engine::HasModulations(steps));

    // With no picture wired in there's nothing to push.
    std::erase_if(push.scene.Graph().wires,
                  [](const auto& wire) { return wire.toInput == 0 && wire.toNode != "viewport"; });
    CHECK_FALSE(engine::CompileProgram(push.scene.Graph()).ShowsPicture());
}

TEST_CASE("push picture: wires move its settings and its fields' without a new shader",
          "[node:push_picture]")
{
    PushScene push;
    const std::string noise = push.Wire(NodeType::Noise, model::kPushSidewaysInput);
    const std::string still = push.Steps()[0].push->function;

    const std::string lfo = push.Wire(NodeType::Lfo, push.InputOf(push.id, "amount"));
    REQUIRE(model::Connect(push.scene.Graph(), lfo, noise, push.InputOf(noise, "scale")));
    const auto steps = push.Steps();
    CHECK(engine::HasModulations(steps));

    const auto low = engine::Modulated(steps, {{lfo, 0.0f}});
    const auto high = engine::Modulated(steps, {{lfo, 1.0f}});
    CHECK(low[0].push->settings.amount < high[0].push->settings.amount);
    CHECK(low[0].push->sideways->numbers != high[0].push->sideways->numbers);
    CHECK(low[0].push->function == still);
    CHECK(high[0].push->function == still);

    // Another field is another shader.
    push.Wire(NodeType::Position, model::kPushUpInput);
    CHECK(push.Steps()[0].push->function != still);
}

TEST_CASE("push picture: effects after it keep what its edges leave see-through",
          "[node:push_picture]")
{
    PushScene push;
    const std::string invert = push.scene.Add(NodeType::Invert);
    model::Connect(push.scene.Graph(), push.id, invert, 0);
    model::Connect(push.scene.Graph(), invert, "viewport", 0);

    const auto steps = push.Steps();
    REQUIRE(steps.size() == 2);
    CHECK(steps[0].push);
    CHECK(steps[1].keepsAlpha);
}

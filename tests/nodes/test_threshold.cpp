// The Threshold node: model/nodes/ThresholdNode.cpp, app/nodes/ThresholdNode.cpp. Driving an ISF shader's
// checkbox, choice and event: tests/nodes/test_isf_shader.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/nodes/ThresholdNode.hpp"

using namespace gv;
using model::NodeType;
using model::ThresholdParams;

namespace {

/// An Envelope wired into a Threshold, run a frame per level in `levels` as the engine runs them: each frame
/// sees the last one's values. The Threshold's value each frame.
auto Frames(test::NodeScene& scene, const std::string& threshold, const std::vector<float>& levels) -> std::vector<float>
{
    const std::string envelope = scene.Add(NodeType::Envelope);
    REQUIRE(model::Connect(scene.Graph(), envelope, threshold, model::ParamInput(scene.Node(threshold), 0)));
    std::vector<float> out;
    model::SignalInputs inputs;
    for (float level : levels)
    {
        inputs.levels[envelope] = level;
        inputs.previous = model::EvaluateSignals(scene.Graph(), inputs);
        out.push_back(inputs.previous.at(threshold));
    }
    return out;
}

} // namespace

TEST_CASE("threshold: on above the level, off below the level less the hysteresis, as it was in between", "[node:threshold]")
{
    CHECK(model::ThresholdOn(false, 0.6f, 0.5f, 0.1f));
    CHECK_FALSE(model::ThresholdOn(false, 0.5f, 0.5f, 0.1f)); // at the level: not above it
    CHECK_FALSE(model::ThresholdOn(false, 0.45f, 0.5f, 0.1f));
    CHECK(model::ThresholdOn(true, 0.45f, 0.5f, 0.1f)); // on, and not yet below 0.4
    CHECK(model::ThresholdOn(true, 0.4f, 0.5f, 0.1f));
    CHECK_FALSE(model::ThresholdOn(true, 0.39f, 0.5f, 0.1f));
    // No hysteresis: off as soon as it's below the level.
    CHECK(model::ThresholdOn(true, 0.5f, 0.5f, 0.f));
    CHECK_FALSE(model::ThresholdOn(true, 0.49f, 0.5f, 0.f));

    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Threshold));
    CHECK(node.id == "threshold-1");
    CHECK(model::Label(node) == "Threshold");
    CHECK(model::ParamsOf<ThresholdParams>(node) == ThresholdParams{0.f, 0.5f, 0.1f});
    CHECK(model::OutputKind(node) == model::PortKind::Number);
}

TEST_CASE("threshold: stays on or off from frame to frame, so a noisy signal near the level doesn't flicker", "[node:threshold]")
{
    test::NodeScene scene;
    const std::string threshold = scene.Add(NodeType::Threshold);
    // Level 0.5, hysteresis 0.1: on above 0.5, off below 0.4.
    CHECK(Frames(scene, threshold, {0.3f, 0.52f, 0.45f, 0.55f, 0.41f, 0.38f, 0.48f, 0.51f, 0.f}) ==
          std::vector<float>{0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f, 1.f, 0.f});

    // Unwired, its input's own number; last frame's value is what it remembers.
    test::NodeScene lone;
    const std::string id = lone.Add(NodeType::Threshold, [](model::Node& n) { model::ParamsOf<ThresholdParams>(n).input = 0.45f; });
    model::SignalInputs inputs;
    CHECK(model::EvaluateSignals(lone.Graph(), inputs).at(id) == 0.f);
    inputs.previous[id] = 1.f;
    CHECK(model::EvaluateSignals(lone.Graph(), inputs).at(id) == 1.f);

    // Its level and hysteresis can be moved by wires too.
    test::NodeScene moved;
    const std::string gate = moved.Add(NodeType::Threshold, [](model::Node& n) { model::ParamsOf<ThresholdParams>(n).input = 0.45f; });
    const std::string lfo = moved.Add(NodeType::Lfo);
    REQUIRE(model::Connect(moved.Graph(), lfo, gate, model::ParamInput(moved.Node(gate), 1)));
    CHECK(model::EvaluateSignals(moved.Graph(), {std::nullopt, 1.5}).at(gate) == 1.f); // the sine's bottom: level 0
    CHECK(model::EvaluateSignals(moved.Graph(), {std::nullopt, 0.5}).at(gate) == 0.f); // its top: level 1
    CHECK(model::ValidateGraph(moved.Graph()).empty());
}

TEST_CASE("threshold: saved and read back with its wire; settings out of range are reported", "[node:threshold]")
{
    test::NodeScene scene;
    const std::string threshold = scene.Add(NodeType::Threshold, [](model::Node& n) {
        n.params = ThresholdParams{0.2f, 0.7f, 0.25f};
        n.depths["level"] = -0.5f;
    });
    REQUIRE(model::Connect(scene.Graph(), scene.Add(NodeType::Envelope), threshold, 0));
    CHECK(test::RoundTrip(scene.Node(threshold)).params == scene.Node(threshold).params);
    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
    CHECK(loaded.performance.scenes.at(0).graph.wires.back().param == "input");

    CHECK(test::ParamErrors(NodeType::Threshold, [](model::Node& n) { model::ParamsOf<ThresholdParams>(n).level = 1.5f; }) ==
          std::vector<std::string>{"Threshold: the level must be between 0 and 1."});
    CHECK(test::ParamErrors(NodeType::Threshold, [](model::Node& n) { model::ParamsOf<ThresholdParams>(n).hysteresis = 0.6f; }) ==
          std::vector<std::string>{"Threshold: the hysteresis must be between 0 and 0.5."});
}

TEST_CASE("threshold: on the canvas, its input, level and hysteresis, and whether it's on now", "[node:threshold]")
{
    test::NodeScene scene;
    const std::string threshold = scene.Add(NodeType::Threshold);
    const std::string envelope = scene.Add(NodeType::Envelope);
    REQUIRE(model::Connect(scene.Graph(), envelope, threshold, 0));
    test::FakeNodeContext context(scene);
    context.signals = {{envelope, 0.8f}, {threshold, 1.f}};

    test::HeadlessUi ui;
    ui.Frame(context, threshold);
    CHECK(context.paramPins == std::vector<app::InputSpec>{{0, {}, model::PortKind::Number, "Input"},
                                                           {1, {}, model::PortKind::Number, "Level"},
                                                           {2, {}, model::PortKind::Number, "Hysteresis"}});
    CHECK(context.edits.empty());
    // The wired input shows the wire's number: no slider, no depth.
    CHECK_FALSE(context.itemRects.contains("How far the wire moves the setting, either side of "
                                           "the slider. Below 0 it moves it the other way."));
    const std::string state = "On (1) or off (0) now. Wire it into a checkbox, a choice or any "
                              "slider.";
    CHECK(context.itemRects.contains(state));

    REQUIRE(app::Ui(NodeType::Threshold).addItems.size() == 1);
    CHECK(std::string(app::Ui(NodeType::Threshold).addItems[0].label) == "Threshold");
    CHECK(app::Ui(NodeType::Threshold).folder == app::AddFolder::Signals);
}

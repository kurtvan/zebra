// The logic nodes (AND, OR, NOT, Toggle, Counter): model/nodes/LogicNode.cpp, app/nodes/LogicNode.cpp. One
// node type, Logic, with its operation in LogicParams::op. A Counter stepping an ISF shader's choice:
// tests/nodes/test_isf_shader.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/nodes/LogicNode.hpp"

using namespace gv;
using model::LogicOp;
using model::LogicParams;
using model::NodeType;

namespace {

auto Of(LogicOp op, std::vector<float> values, int count = 4) -> LogicParams
{
    LogicParams params = model::LogicDefaults(op);
    params.values = std::move(values);
    params.count = count;
    return params;
}

auto AddLogic(test::NodeScene& scene, LogicOp op) -> std::string
{
    return scene.Add(NodeType::Logic, [op](model::Node& node) { node.params = model::LogicDefaults(op); });
}

/// An LFO-free source: a Threshold whose input is set per frame, wired into `logic`'s input. The logic node's
/// value each frame, run as the engine runs them: each frame sees the last one's values.
auto Frames(test::NodeScene& scene, const std::string& logic, const std::vector<float>& ons) -> std::vector<float>
{
    const std::string source = scene.Add(NodeType::Threshold);
    REQUIRE(model::Connect(scene.Graph(), source, logic, model::ParamInput(scene.Node(logic), 0)));
    REQUIRE(model::ValidateGraph(scene.Graph()).empty());
    std::vector<float> out;
    model::SignalInputs inputs;
    for (float on : ons)
    {
        model::ParamsOf<model::ThresholdParams>(scene.Node(source)).input = on;
        inputs.previous = model::EvaluateSignals(scene.Graph(), inputs);
        out.push_back(inputs.previous.at(logic));
    }
    return out;
}

} // namespace

TEST_CASE("logic: AND, OR and NOT of on/off inputs, each on from 0.5, out exactly 0 or 1", "[node:logic]")
{
    CHECK(model::LogicOutput(Of(LogicOp::And, {1.f, 1.f, 1.f}), {}) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::And, {1.f, 0.f, 1.f}), {}) == 0.f);
    CHECK(model::LogicOutput(Of(LogicOp::And, {0.5f, 0.7f}), {}) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::And, {0.49f, 1.f}), {}) == 0.f);
    CHECK(model::LogicOutput(Of(LogicOp::Or, {0.f, 0.f, 0.f}), {}) == 0.f);
    CHECK(model::LogicOutput(Of(LogicOp::Or, {0.f, 0.6f}), {}) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::Not, {0.f}), {}) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::Not, {1.f}), {}) == 0.f);
    // An empty input changes nothing: AND's are on, OR's off.
    CHECK(model::LogicDefaults(LogicOp::And).values == std::vector<float>{1.f, 1.f});
    CHECK(model::LogicDefaults(LogicOp::Or).values == std::vector<float>{0.f, 0.f});
    CHECK(model::LogicDefaults(LogicOp::Not).values == std::vector<float>{0.f});

    // Wired, an input reads its wire on from 0.5, whatever its checkbox.
    test::NodeScene scene;
    const std::string gate = AddLogic(scene, LogicOp::And);
    CHECK(gate == "logic-1");
    CHECK(model::Label(scene.Node(gate)) == "AND");
    CHECK(model::OutputKind(scene.Node(gate)) == model::PortKind::Number);
    const std::string lfo = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), lfo, gate, model::ParamInput(scene.Node(gate), 0)));
    CHECK(model::EvaluateSignals(scene.Graph(), {std::nullopt, 0.5}).at(gate) == 1.f); // the sine's top
    CHECK(model::EvaluateSignals(scene.Graph(), {std::nullopt, 1.5}).at(gate) == 0.f); // its bottom
    CHECK(model::EvaluateSignals(scene.Graph(), {std::nullopt, 0.0}).at(gate) == 1.f); // the middle: 0.5 is on
}

TEST_CASE("logic: Toggle flips on each rise of its input and holds in between", "[node:logic]")
{
    CHECK(model::LogicOutput(Of(LogicOp::Toggle, {1.f}), 0.f) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::Toggle, {1.f}), 1.f) == 0.f);
    CHECK(model::LogicOutput(Of(LogicOp::Toggle, {0.f}), 1.f) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::Toggle, {0.f}), {}) == 0.f);

    test::NodeScene scene;
    const std::string toggle = AddLogic(scene, LogicOp::Toggle);
    // Held on for three frames flips once; the first frame has no last frame, so nothing rises.
    CHECK(Frames(scene, toggle, {1.f, 0.f, 1.f, 1.f, 1.f, 0.f, 1.f, 0.f, 0.f, 1.f}) ==
          std::vector<float>{0.f, 0.f, 1.f, 1.f, 1.f, 1.f, 0.f, 0.f, 0.f, 1.f});
}

TEST_CASE("logic: Counter steps on each rise of its input, from 0 to 1, and wraps after its count", "[node:logic]")
{
    CHECK(model::LogicOutput(Of(LogicOp::Counter, {1.f}, 3), {}) == 0.5f);
    CHECK(model::LogicOutput(Of(LogicOp::Counter, {1.f}, 3), 0.5f) == 1.f);
    CHECK(model::LogicOutput(Of(LogicOp::Counter, {1.f}, 3), 1.f) == 0.f); // wraps
    CHECK(model::LogicOutput(Of(LogicOp::Counter, {0.f}, 3), 0.5f) == 0.5f);
    CHECK(model::LogicOutput(Of(LogicOp::Counter, {1.f}, 5), 0.25f) == 0.5f);

    test::NodeScene scene;
    const std::string counter = AddLogic(scene, LogicOp::Counter);
    CHECK(model::Label(scene.Node(counter)) == "Counter");
    model::ParamsOf<LogicParams>(scene.Node(counter)).count = 3;
    CHECK(Frames(scene, counter, {0.f, 1.f, 1.f, 0.f, 1.f, 0.f, 1.f, 0.f, 1.f}) ==
          std::vector<float>{0.f, 0.5f, 0.5f, 0.5f, 1.f, 1.f, 0.f, 0.f, 0.5f});
}

TEST_CASE("logic: AND and OR grow an input as the last is wired, and shrink back; the others have one", "[node:logic]")
{
    test::NodeScene scene;
    const std::string gate = AddLogic(scene, LogicOp::Or);
    const std::string lfo = scene.Add(NodeType::Lfo);
    const auto values = [&] { return model::ParamsOf<LogicParams>(scene.Node(gate)).values; };
    CHECK(model::ParamsFor(scene.Node(gate)).size() == 2);
    model::Connect(scene.Graph(), lfo, gate, 1);
    CHECK(values() == std::vector<float>{0.f, 0.f, 0.f});
    CHECK(model::ParamsFor(scene.Node(gate)).size() == 3);
    model::Disconnect(scene.Graph(), gate, 1);
    CHECK(values().size() == 2);
    for (int i = 0; i < model::kMaxLogicInputs; ++i)
        model::Connect(scene.Graph(), lfo, gate, i);
    CHECK(values().size() == static_cast<size_t>(model::kMaxLogicInputs));
    CHECK(model::ValidateGraph(scene.Graph()).empty());

    const std::string both = AddLogic(scene, LogicOp::And);
    model::Connect(scene.Graph(), lfo, both, 1);
    CHECK(model::ParamsOf<LogicParams>(scene.Node(both)).values == std::vector<float>{1.f, 1.f, 1.f});

    for (LogicOp op : {LogicOp::Not, LogicOp::Toggle, LogicOp::Counter})
    {
        const std::string one = AddLogic(scene, op);
        model::Connect(scene.Graph(), lfo, one, 0);
        CHECK(model::ParamsOf<LogicParams>(scene.Node(one)).values.size() == 1);
    }
    CHECK(model::ParamsFor(scene.Node("logic-5")).size() == 2); // the Counter's input and its count
    CHECK(model::ValidateGraph(scene.Graph()).empty());
}

TEST_CASE("logic: saved and read back with its wires; bad settings are reported", "[node:logic]")
{
    test::NodeScene scene;
    const std::string lfo = scene.Add(NodeType::Lfo);
    const std::string gate = AddLogic(scene, LogicOp::And);
    model::Connect(scene.Graph(), lfo, gate, 1);
    const std::string counter = AddLogic(scene, LogicOp::Counter);
    model::ParamsOf<LogicParams>(scene.Node(counter)).count = 7;
    model::Connect(scene.Graph(), gate, counter, 0);
    for (const std::string& id : {gate, counter, AddLogic(scene, LogicOp::Not), AddLogic(scene, LogicOp::Toggle)})
        CHECK(test::RoundTrip(scene.Node(id)) == scene.Node(id));
    const auto loaded = model::ParsePerformance(model::SerializePerformance(scene.performance));
    REQUIRE(loaded.ok);
    CHECK(loaded.performance.scenes.at(0).graph == scene.Graph());
    CHECK(loaded.performance.scenes.at(0).graph.wires.back().param == "a");

    CHECK(test::ParamErrors(NodeType::Logic, [](model::Node& n) { model::ParamsOf<LogicParams>(n).values = {1.f, 0.5f}; }) ==
          std::vector<std::string>{"AND: each input must be on or off."});
    CHECK(test::ParamErrors(NodeType::Logic, [](model::Node& n) { n.params = Of(LogicOp::Counter, {0.f}, 1); }) ==
          std::vector<std::string>{"Counter: the count must be between 2 and 32."});
    CHECK(test::ParamErrors(NodeType::Logic, [](model::Node& n) { n.params = Of(LogicOp::Not, {0.f, 0.f}); }) ==
          std::vector<std::string>{"NOT: it has the wrong number of inputs."});
}

TEST_CASE("logic: on the canvas, checkboxes for AND, OR and NOT, a note for Toggle and Counter, and its output now", "[node:logic]")
{
    test::NodeScene scene;
    const std::string gate = AddLogic(scene, LogicOp::Or);
    const std::string counter = AddLogic(scene, LogicOp::Counter);
    test::FakeNodeContext context(scene);
    context.signals = {{gate, 1.f}, {counter, 0.5f}};
    test::HeadlessUi ui;
    ui.Frame(context, gate);
    CHECK(context.paramPins == std::vector<app::InputSpec>{{0, {}, model::PortKind::Number, "a"}, {1, {}, model::PortKind::Number, "b"}});
    const std::string output = "Its output now: on (1) or off (0), or a counter's step from 0 to 1. Wire it into a checkbox, a choice or any setting.";
    CHECK(context.itemRects.contains(output));
    const auto controls = app::NodeControls(scene.Node(gate), context);
    CHECK(std::ranges::count_if(controls, [](const app::Control& c) { return c.kind == app::Control::Kind::Checkbox; }) == 2);
    CHECK(context.edits.empty());

    context.paramPins.clear();
    ui.Frame(context, counter);
    CHECK(context.paramPins == std::vector<app::InputSpec>{{0, {}, model::PortKind::Number, "Input"}, {1, {}, model::PortKind::Number, "Count"}});
    const auto counterControls = app::NodeControls(scene.Node(counter), context);
    REQUIRE_FALSE(counterControls.empty());
    CHECK(counterControls[0].kind == app::Control::Kind::Text); // its input has nothing to set

    const auto& items = app::Ui(NodeType::Logic).addItems;
    REQUIRE(items.size() == 5);
    for (size_t i = 0; i < items.size(); ++i)
    {
        model::Node node;
        node.params = LogicParams{};
        items[i].configure(node);
        CHECK(std::string(items[i].label) == model::LogicOpName(model::ParamsOf<LogicParams>(node).op));
    }
    CHECK(app::Ui(NodeType::Logic).folder == app::AddFolder::Signals);
}

TEST_CASE("logic: a wired Toggle says nothing about picking an option", "[node:logic]")
{
    test::NodeScene scene;
    const std::string toggle = AddLogic(scene, LogicOp::Toggle);
    const std::string source = scene.Add(NodeType::Threshold);
    const int input = model::ParamInput(scene.Node(toggle), 0);
    REQUIRE(model::Connect(scene.Graph(), source, toggle, input));

    test::FakeNodeContext context(scene);
    context.signals = {{source, 1.f}, {toggle, 1.f}};
    test::HeadlessUi ui;

    const std::string text = ui.TextOf(context, toggle);
    INFO(text);
    CHECK(text.find("now ?") == std::string::npos);
    CHECK(std::ranges::none_of(context.tooltips, [](const std::string& tip) {
        return tip.find("The wire picks") != std::string::npos;
    }));
}

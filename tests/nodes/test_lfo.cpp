// The LFO node: model/nodes/LfoNode.cpp, app/nodes/LfoNode.cpp. Driving Opacity: tests/nodes/test_opacity.cpp and
// tests/gl/test_effect_nodes.cpp.

#include "nodes/NodeTestKit.hpp"

#include "model/nodes/LfoNode.hpp"

#include <catch2/matchers/catch_matchers_floating_point.hpp>

#include <cmath>

using namespace gv;
using Catch::Matchers::WithinAbs;
using model::LfoShape;
using model::NodeType;

namespace {

auto Lfo(LfoShape shape, float phase = 0.f) -> model::Node
{
    test::NodeScene scene;
    return scene.Node(scene.Add(NodeType::Lfo, [&](model::Node& node) {
        model::ParamsOf<model::LfoParams>(node).shape = shape;
        model::ParamsOf<model::LfoParams>(node).phase = phase;
    }));
}

/// The LFO's value at `beats` into a running clock's song.
auto AtBeat(const model::Node& node, double beats) -> float
{
    return model::Def(NodeType::Lfo).signal(node, {beats, 999.0});
}

} // namespace

TEST_CASE("lfo: a Number output, no other inputs; a sine every beat, or every 2 s with no clock", "[node:lfo]")
{
    const auto node = Lfo(LfoShape::Sine);
    CHECK(node.id == "lfo-1");
    CHECK(model::OutputKind(node) == model::PortKind::Number);
    CHECK(model::InputCount(node) == 2); // only the modulation inputs of its phase and its cycle without a clock
    CHECK(model::ParamsOf<model::LfoParams>(node) == model::LfoParams{LfoShape::Sine, 1.f, 0.f, 2.0});
}

TEST_CASE("lfo: each shape at known points of its cycle", "[node:lfo]")
{
    CHECK_THAT(AtBeat(Lfo(LfoShape::Sine), 0.0), WithinAbs(0.5, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Sine), 0.25), WithinAbs(1.0, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Sine), 0.75), WithinAbs(0.0, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Triangle), 0.0), WithinAbs(0.0, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Triangle), 0.25), WithinAbs(0.5, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Triangle), 0.5), WithinAbs(1.0, 1e-5));
    CHECK_THAT(AtBeat(Lfo(LfoShape::Saw), 0.75), WithinAbs(0.75, 1e-5));
    CHECK(AtBeat(Lfo(LfoShape::Square), 0.25) == 1.f);
    CHECK(AtBeat(Lfo(LfoShape::Square), 0.75) == 0.f);
    // Phase shifts the cycle; whole cycles later it's the same.
    CHECK(AtBeat(Lfo(LfoShape::Square, 0.5f), 0.25) == 0.f);
    CHECK_THAT(AtBeat(Lfo(LfoShape::Saw, 0.25f), 3.25), WithinAbs(0.5, 1e-5));
}

TEST_CASE("lfo: follows the clock's song position in beats, and its fallback period without one", "[node:lfo]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Lfo, [](model::Node& node) {
        auto& params = model::ParamsOf<model::LfoParams>(node);
        params.shape = LfoShape::Saw;
        params.beats = 4.f;
        params.periodSeconds = 10.0;
    });
    // With a clock: one cycle every 4 beats, whatever the time.
    CHECK_THAT(model::EvaluateSignals(scene.Graph(), {1.0, 3.0}).at(id), WithinAbs(0.25, 1e-5));
    CHECK_THAT(model::EvaluateSignals(scene.Graph(), {6.0, 3.0}).at(id), WithinAbs(0.5, 1e-5));
    // Without: one cycle every 10 seconds.
    CHECK_THAT(model::EvaluateSignals(scene.Graph(), {std::nullopt, 3.0}).at(id), WithinAbs(0.3, 1e-5));
    CHECK_THAT(model::EvaluateSignals(scene.Graph(), {std::nullopt, 17.5}).at(id), WithinAbs(0.75, 1e-5));
    // Only Number outputs have a value.
    CHECK(model::EvaluateSignals(scene.Graph(), {}).size() == 1);
}

TEST_CASE("lfo: an LFO or an Envelope moves its cycle without a clock, this frame, whatever order the nodes are in", "[node:lfo]")
{
    test::NodeScene scene;
    // Added first, so only wire order puts its driver before it.
    const std::string lfo = scene.Add(NodeType::Lfo, [](model::Node& node) {
        model::ParamsOf<model::LfoParams>(node) = {LfoShape::Saw, 1.f, 0.f, 10.0};
        // A full signal: twice as long, half the track (0.1 to 60 s by ratio) times the depth along.
        node.depths["periodSeconds"] = static_cast<float>(2.0 * std::log(2.0) / std::log(60.0 / 0.1));
    });
    const int period = model::ParamInput(scene.Node(lfo), 1);
    const model::SignalInputs fiveSeconds{std::nullopt, 5.0};
    CHECK_THAT(model::EvaluateSignals(scene.Graph(), fiveSeconds).at(lfo), WithinAbs(0.5, 1e-5)); // 5 s of 10

    SECTION("an LFO")
    {
        const std::string driver = scene.Add(NodeType::Lfo, [](model::Node& node) {
            model::ParamsOf<model::LfoParams>(node) = {LfoShape::Square, 1.f, 0.f, 40.0}; // high for its first 20 s
        });
        REQUIRE(model::Connect(scene.Graph(), driver, lfo, period));
        REQUIRE(model::ValidateGraph(scene.Graph()).empty());
        const auto values = model::EvaluateSignals(scene.Graph(), fiveSeconds);
        CHECK(values.at(driver) == 1.f);
        CHECK_THAT(values.at(lfo), WithinAbs(0.25, 1e-4)); // 5 s of 20
    }
    SECTION("an Envelope")
    {
        const std::string envelope = scene.Add(NodeType::Envelope);
        REQUIRE(model::Connect(scene.Graph(), envelope, lfo, period));
        REQUIRE(model::ValidateGraph(scene.Graph()).empty());
        auto inputs = fiveSeconds;
        inputs.levels[envelope] = 1.f;
        CHECK_THAT(model::EvaluateSignals(scene.Graph(), inputs).at(lfo), WithinAbs(0.25, 1e-4));
        inputs.levels[envelope] = 0.5f; // the middle: the slider's own 10 s
        CHECK_THAT(model::EvaluateSignals(scene.Graph(), inputs).at(lfo), WithinAbs(0.5, 1e-4));
    }
}

TEST_CASE("lfo: Number nodes moving each other in a loop are refused, in plain words", "[node:lfo]")
{
    test::NodeScene scene;
    const std::string a = scene.Add(NodeType::Lfo);
    const std::string b = scene.Add(NodeType::Lfo);
    REQUIRE(model::Connect(scene.Graph(), a, b, model::ParamInput(scene.Node(b), 0)));
    const auto errors = model::ConnectErrors(scene.Graph(), b, a, model::ParamInput(scene.Node(a), 1));
    CHECK(test::Messages(errors) == std::vector<std::string>{"LFO: this would make a loop, where its number ends up moving its own settings."});
    // Into itself, too.
    CHECK(test::Messages(model::ConnectErrors(scene.Graph(), a, a, model::ParamInput(scene.Node(a), 0))).size() == 1);
}

TEST_CASE("lfo: its settings' ranges", "[node:lfo]")
{
    auto set = [](float beats, float phase, double period) {
        return [=](model::Node& node) {
            auto& params = model::ParamsOf<model::LfoParams>(node);
            params.beats = beats;
            params.phase = phase;
            params.periodSeconds = period;
        };
    };
    CHECK(test::ParamErrors(NodeType::Lfo, set(0.25f, 1.f, 60.0)).empty());
    CHECK(test::ParamErrors(NodeType::Lfo, set(3.f, 0.f, 2.0)) == std::vector<std::string>{"LFO: a cycle is 1/4, 1/2, 1, 2, 4 or 8 beats."});
    CHECK(test::ParamErrors(NodeType::Lfo, set(1.f, 1.5f, 0.0)) ==
          std::vector<std::string>{"LFO: phase must be between 0 and 1.", "LFO: the cycle without a clock must be between 0.1 and 60 seconds."});
}

TEST_CASE("lfo: saved and read back", "[node:lfo]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Lfo, [](model::Node& n) {
        model::ParamsOf<model::LfoParams>(n) = {LfoShape::Square, 0.5f, 0.25f, 7.5};
    }));
    CHECK(test::RoundTrip(node) == node);
    const auto [read, issues] = test::ReadNode(NodeType::Lfo, {{"shape", "triangle"}, {"beats", 8}});
    CHECK(model::ParamsOf<model::LfoParams>(read).shape == LfoShape::Triangle);
    CHECK(model::ParamsOf<model::LfoParams>(read).beats == 8.f);
    CHECK(issues.empty());
    CHECK(test::ReadNode(NodeType::Lfo, {{"shape", "wobble"}}).second.size() == 1);
}

TEST_CASE("lfo: the plotted wave is its output: each shape, with the phase applied", "[node:lfo]")
{
    for (auto shape : {LfoShape::Sine, LfoShape::Triangle, LfoShape::Saw, LfoShape::Square})
    {
        for (float phase : {0.f, 0.25f, 0.6f})
        {
            INFO("shape " << static_cast<int>(shape) << ", phase " << phase);
            const auto node = Lfo(shape, phase);
            const auto& params = model::ParamsOf<model::LfoParams>(node);
            const auto curve = model::LfoCurve(params, 8);
            REQUIRE(curve.size() == 8);
            // Sample i is the output i/8 of a cycle in: at beat i/8 on a 1-beat clock.
            for (size_t i = 0; i < curve.size(); ++i)
                CHECK(curve[i] == AtBeat(node, static_cast<double>(i) / 8.0));
        }
    }
    // Known points: a triangle starting a quarter in rises from 0.5; a square half a cycle on starts low.
    CHECK(model::LfoCurve(model::ParamsOf<model::LfoParams>(Lfo(LfoShape::Triangle, 0.25f)), 4) == std::vector<float>{0.5f, 1.f, 0.5f, 0.f});
    CHECK(model::LfoCurve(model::ParamsOf<model::LfoParams>(Lfo(LfoShape::Square, 0.5f)), 4) == std::vector<float>{0.f, 0.f, 1.f, 1.f});
}

TEST_CASE("lfo: the playhead is where the cycle is, and sits on the curve at the output, whatever the phase", "[node:lfo]")
{
    for (float phase : {0.f, 0.3f, 0.75f})
    {
        INFO("phase " << phase);
        auto params = model::ParamsOf<model::LfoParams>(Lfo(LfoShape::Saw, phase));
        params.beats = 2.f;
        params.periodSeconds = 4.0;
        // 5 beats on a 2-beat cycle: half way; 3 s with no clock on a 4 s period: three quarters.
        CHECK(model::LfoPosition(params, {5.0, 99.0}) == 0.5);
        CHECK(model::LfoPosition(params, {std::nullopt, 3.0}) == 0.75);
        for (const model::SignalInputs inputs : {model::SignalInputs{5.0, 0.0}, model::SignalInputs{std::nullopt, 3.0}})
        {
            model::Node node = Lfo(LfoShape::Saw);
            model::ParamsOf<model::LfoParams>(node) = params;
            CHECK(model::LfoValueAt(params, model::LfoPosition(params, inputs)) == model::Def(NodeType::Lfo).signal(node, inputs));
        }
    }
}

TEST_CASE("lfo: on the canvas, its shape, rate, phase and period, and its wave with a playhead", "[node:lfo]")
{
    CHECK(test::ControlById(NodeType::Lfo, "##beats").options.size() == std::size(model::kLfoBeats));
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Lfo);
    test::FakeNodeContext context(scene);
    context.signalInputs = {1.25, 0.0};
    test::HeadlessUi ui;
    ui.Frame(context, id);
    CHECK(context.edits.empty());
    // The plot: the node's width, about 34 px tall.
    const auto plot = context.itemRects.at("One cycle of the LFO, and where it is now (the dot). Wire it into a setting's diamond to move that setting.");
    CHECK(plot.second.x - plot.first.x == context.width);
    CHECK(plot.second.y - plot.first.y == 34.f);
    // A change of shape draws again without trouble.
    model::ParamsOf<model::LfoParams>(scene.Node(id)).shape = LfoShape::Square;
    ui.Frame(context, id);
    CHECK(context.edits.empty());
}

// The Beat node: model/nodes/BeatNode.cpp, app/nodes/BeatNode.cpp. Its listening:
// tests/engine/test_beat_tracker.cpp; its numbers: tests/engine/test_beat_pulse.cpp; in a scene:
// tests/engine/test_scene_audio.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::BeatOutput;
using model::BeatParams;
using model::NodeType;
using model::PulseShape;

namespace {

const char* const kShapeTip =
    "Exponential: a sharp hit. Linear: a straight fall. Gate: full, then off (strobes).";
const char* const kStrengthTip =
    "Strong beats jump higher than soft ones. Off: every beat jumps to 1.";
const char* const kMeasuredLeadTip = "Fires early by the measured time from sound to screen (40 ms "
                                     "until it's measured), so the flash lands "
                                     "on the beat you hear. Off: set the lead yourself.";
const char* const kPlotTip =
    "The number over the last two seconds. Wire it into a setting's diamond to move that setting.";

} // namespace

TEST_CASE("beat: one Audio input, a Number output; a pulse by default", "[node:beat]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Beat));

    CHECK(node.id == "beat-1");
    CHECK(model::OutputKind(node) == model::PortKind::Number);
    CHECK(model::InputCount(node) ==
          3); // the audio, then the decay's and the lead's modulation inputs
    CHECK(model::InputKind(node, 0) == model::PortKind::Audio);
    CHECK(model::ParamsOf<BeatParams>(node) ==
          BeatParams{BeatOutput::Pulse, PulseShape::Exponential, 0.25, false, true, 40.0});
}

TEST_CASE("beat: its value is the number the engine worked out for it, 0 before any", "[node:beat]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Beat);
    model::SignalInputs inputs;

    CHECK(model::EvaluateSignals(scene.Graph(), inputs).at(id) == 0.f);

    inputs.levels[id] = 0.8f;
    CHECK(model::EvaluateSignals(scene.Graph(), inputs).at(id) == 0.8f);
}

TEST_CASE("beat: its settings' ranges", "[node:beat]")
{
    auto set = [](double decay, double lead) {
        return [=](model::Node& node) {
            auto& params = model::ParamsOf<BeatParams>(node);
            params.decayBeats = decay;
            params.leadMs = lead;
        };
    };

    CHECK(test::ParamErrors(NodeType::Beat, set(0.05, 0.0)).empty());
    CHECK(test::ParamErrors(NodeType::Beat, set(1.0, 200.0)).empty());
    CHECK(test::ParamErrors(NodeType::Beat, set(1.5, -1.0)) ==
          std::vector<std::string>{"Beat: decay must be between 0.05 and 1 beat.",
                                   "Beat: lead must be between 0 and 200 ms."});
}

TEST_CASE("beat: saved and read back", "[node:beat]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::Beat, [](model::Node& n) {
        model::ParamsOf<BeatParams>(n) = {
            BeatOutput::Phase, PulseShape::Gate, 0.5, true, false, 75.0};
    }));
    CHECK(test::RoundTrip(node) == node);

    const auto [read, issues] =
        test::ReadNode(NodeType::Beat, {{"output", "tempo"}, {"shape", "linear"}});
    CHECK(model::ParamsOf<BeatParams>(read) ==
          BeatParams{BeatOutput::Tempo, PulseShape::Linear, 0.25, false, true, 40.0});
    CHECK(issues.empty());

    CHECK(test::ReadNode(NodeType::Beat, {{"output", "loudness"}}).second.size() == 1);
    CHECK(test::ReadNode(NodeType::Beat, {{"shape", "sine"}}).second.size() == 1);
}

TEST_CASE(
    "beat: on the canvas, the pulse's settings only for a pulse, the lead only when set by hand",
    "[node:beat]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Beat);
    test::FakeNodeContext context(scene);
    context.signals[id] = 0.5f;
    test::HeadlessUi ui;

    ui.Frame(context, id);
    CHECK(context.edits.empty());
    CHECK(context.inputRows ==
          std::vector<app::InputSpec>{{0, {}, model::PortKind::Audio, "Audio"}});
    CHECK(context.itemRects.count(kShapeTip) == 1);
    CHECK(context.itemRects.count(kStrengthTip) == 1);
    CHECK(context.itemRects.count(kPlotTip) == 1);
    CHECK(context.paramPins.size() == 1); // the decay; the lead follows the measured delay

    // Turning the measured lead off shows the lead's slider.
    ui.Click(context, id, test::HeadlessUi::Centre(context, kMeasuredLeadTip));
    CHECK(context.LastEdit() == "Turn Off Beat Measured Lead");
    CHECK_FALSE(model::ParamsOf<BeatParams>(scene.Node(id)).measuredLead);
    context.paramPins.clear();
    ui.Frame(context, id);
    CHECK(context.paramPins.size() == 2);

    // A tempo has no pulse to shape.
    model::ParamsOf<BeatParams>(scene.Node(id)).output = BeatOutput::Tempo;
    context.itemRects.clear();
    context.paramPins.clear();
    ui.Frame(context, id);
    CHECK(context.paramPins.size() == 1); // the lead
    CHECK(context.itemRects.count(kShapeTip) == 0);
    CHECK(context.itemRects.count(kStrengthTip) == 0);
}

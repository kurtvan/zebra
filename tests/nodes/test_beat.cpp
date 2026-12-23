// The Beat node: model/nodes/BeatNode.cpp, app/nodes/BeatNode.cpp. Its listening:
// tests/engine/test_beat_tracker.cpp; its numbers: tests/engine/test_beat_pulse.cpp; in a scene:
// tests/engine/test_scene_audio.cpp.

#include "nodes/NodeTestKit.hpp"
#include "thumbnails/SignalHistory.hpp"

using namespace gv;
using model::BeatParams;
using model::NodeType;
using model::PulseShape;

namespace {

const char* const kShapeTip = "How the pulse falls. Exponential: a sharp hit. Linear: a straight "
                              "fall. Gate: full, then off (strobes).";
const char* const kStrengthTip =
    "Strong beats pulse higher than soft ones. Off: every beat jumps to 1.";
const char* const kMeasuredLeadTip = "Fires early by the measured time from sound to screen (40 ms "
                                     "until it's measured), so the flash lands on the beat you "
                                     "hear. Off: set the lead yourself.";

} // namespace

TEST_CASE("beat: one Audio input; Pulse, Phase and Tempo outputs; a sharp quarter-beat pulse",
          "[node:beat]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::Beat));
    const auto outputs = model::Outputs(node);

    CHECK(node.id == "beat-1");
    REQUIRE(outputs.size() == 3);
    CHECK(model::OutputIndex(node, "pulse") == model::kBeatPulseOutput);
    CHECK(model::OutputIndex(node, "phase") == model::kBeatPhaseOutput);
    CHECK(model::OutputIndex(node, "tempo") == model::kBeatTempoOutput);
    for (const auto& output : outputs)
        CHECK(output.kind == model::PortKind::Number);

    CHECK(model::InputCount(node) == 3); // the audio, then the decay's and the lead's modulation
    CHECK(model::InputKind(node, 0) == model::PortKind::Audio);
    CHECK(model::ParamsOf<BeatParams>(node) ==
          BeatParams{PulseShape::Exponential, 0.25, false, true, 40.0});
}

TEST_CASE("beat: each output is the number the engine worked out for it, 0 before any",
          "[node:beat]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Beat);
    const std::string phase = model::SignalKey(id, model::kBeatPhaseOutput);
    const std::string tempo = model::SignalKey(id, model::kBeatTempoOutput);
    model::SignalInputs inputs;

    const auto before = model::EvaluateSignals(scene.Graph(), inputs);
    CHECK(before.at(id) == 0.f);
    CHECK(before.at(phase) == 0.f);
    CHECK(before.at(tempo) == 0.f);

    inputs.levels[id] = 0.8f;
    inputs.levels[phase] = 0.3f;
    inputs.levels[tempo] = 0.5f;
    const auto after = model::EvaluateSignals(scene.Graph(), inputs);
    CHECK(after.at(id) == 0.8f); // the pulse, the first output, keeps the node's id
    CHECK(after.at(phase) == 0.3f);
    CHECK(after.at(tempo) == 0.5f);
}

TEST_CASE("beat: its preview draws a graph per output", "[node:beat]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Beat);
    const auto& node = scene.Node(id);

    CHECK(thumbnails::SignalShapeOf(node) == thumbnails::SignalShape::Graph);
    CHECK(thumbnails::SignalSourcesOf(node) ==
          std::vector<thumbnails::SignalSource>{{"pulse", id},
                                                {"phase", model::SignalKey(id, 1)},
                                                {"tempo", model::SignalKey(id, 2)}});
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
        model::ParamsOf<BeatParams>(n) = {PulseShape::Gate, 0.5, true, false, 75.0};
    }));
    CHECK(test::RoundTrip(node) == node);

    const auto [read, issues] = test::ReadNode(NodeType::Beat, {{"shape", "linear"}});
    CHECK(model::ParamsOf<BeatParams>(read) ==
          BeatParams{PulseShape::Linear, 0.25, false, true, 40.0});
    CHECK(issues.empty());

    CHECK(test::ReadNode(NodeType::Beat, {{"shape", "sine"}}).second.size() == 1);
}

TEST_CASE("beat: on the canvas, the pulse's settings; the lead's slider only when set by hand",
          "[node:beat]")
{
    test::NodeScene scene;
    const std::string id = scene.Add(NodeType::Beat);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;

    ui.Frame(context, id);
    CHECK(context.edits.empty());
    CHECK(context.inputRows ==
          std::vector<app::InputSpec>{{0, {}, model::PortKind::Audio, "Audio"}});
    CHECK(context.itemRects.count(kShapeTip) == 1);
    CHECK(context.itemRects.count(kStrengthTip) == 1);
    CHECK(context.paramPins.size() == 1); // the decay; the lead follows the measured delay

    // Turning the measured lead off shows the lead's slider.
    ui.Click(context, id, test::HeadlessUi::Centre(context, kMeasuredLeadTip));
    CHECK(context.LastEdit() == "Turn Off Beat Measured Lead");
    CHECK_FALSE(model::ParamsOf<BeatParams>(scene.Node(id)).measuredLead);

    context.paramPins.clear();
    ui.Frame(context, id);
    CHECK(context.paramPins.size() == 2);
}

TEST_CASE("beat: its tempo as text, dimmed while not locked, a dash before any tempo",
          "[node:beat]")
{
    const std::string id = "beat-1";
    model::SignalValues levels;

    const auto before = app::nodes::ReadBeatTempo(levels, id);
    CHECK(before.text == "— BPM");
    CHECK_FALSE(before.locked);

    levels[model::SignalKey(id, model::kBeatBpmLevel)] = 137.8f;
    levels[model::SignalKey(id, model::kBeatLockedLevel)] = 1.f;
    const auto locked = app::nodes::ReadBeatTempo(levels, id);
    CHECK(locked.text == "138 BPM");
    CHECK(locked.locked);

    levels[model::SignalKey(id, model::kBeatLockedLevel)] = 0.f;
    const auto held = app::nodes::ReadBeatTempo(levels, id);
    CHECK(held.text == "138 BPM");
    CHECK_FALSE(held.locked);
}

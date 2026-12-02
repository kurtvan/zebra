// The Audio In node: model/nodes/AudioInNode.cpp, app/nodes/AudioInNode.cpp. What follows it: test_envelope.cpp;
// what it hears from the timeline: engine/test_timeline_playback.cpp.

#include "nodes/NodeTestKit.hpp"

using namespace gv;
using model::AudioInParams;
using model::AudioSource;
using model::NodeType;

TEST_CASE("audio in: one Audio output, no inputs, the live input by default", "[node:audio_in]")
{
    test::NodeScene scene;
    const auto& node = scene.Node(scene.Add(NodeType::AudioIn));
    CHECK(node.id == "audio-1");
    CHECK(model::Label(node) == "Audio In");
    CHECK(model::OutputKind(node) == model::PortKind::Audio);
    CHECK(model::InputCount(node) == 0);
    CHECK(model::Def(NodeType::AudioIn).signal == nullptr); // its audio goes to the engine, not a number
    CHECK(model::ParamsOf<AudioInParams>(node) == AudioInParams{AudioSource::Live, ""});
    CHECK(model::ValidateGraph(scene.Graph()).empty());
}

TEST_CASE("audio in: its source saved and read back; older shows hear the live input", "[node:audio_in]")
{
    test::NodeScene scene;
    auto& node = scene.Node(scene.Add(NodeType::AudioIn));
    node.x = 40.f;
    CHECK(test::RoundTrip(node) == node);
    CHECK(model::NodeTypeFromJson("audioIn") == NodeType::AudioIn);
    for (const auto& params : {AudioInParams{AudioSource::Track, "track-2"}, {AudioSource::Track, ""}, {AudioSource::Both, "track-1"}})
    {
        model::ParamsOf<AudioInParams>(node) = params;
        CHECK(test::RoundTrip(node) == node);
    }

    const auto [old, oldIssues] = test::ReadNode(NodeType::AudioIn, {{"unused", 1}});
    CHECK(oldIssues.empty());
    CHECK(model::ParamsOf<AudioInParams>(old).source == AudioSource::Live);
    const auto [both, bothIssues] = test::ReadNode(NodeType::AudioIn, {{"source", "both"}, {"track", "track-3"}});
    CHECK(model::ParamsOf<AudioInParams>(both) == AudioInParams{AudioSource::Both, "track-3"});
    const auto [bad, badIssues] = test::ReadNode(NodeType::AudioIn, {{"source", "radio"}});
    REQUIRE(badIssues.size() == 1);
    CHECK(badIssues[0].message.find("unknown source \"radio\"") != std::string::npos);
    CHECK(model::ParamsOf<AudioInParams>(bad).source == AudioSource::Live);
}

TEST_CASE("audio in: on the canvas, a source to pick, then the track", "[node:audio_in]")
{
    test::NodeScene scene;
    model::AddTrack(scene.performance.timeline, "Drums");
    model::AddTrack(scene.performance.timeline, "Pad");
    const std::string id = scene.Add(NodeType::AudioIn);
    test::FakeNodeContext context(scene);
    test::HeadlessUi ui;
    const int sources = test::IndexOf(NodeType::AudioIn, test::ControlById(NodeType::AudioIn, "##source"));
    const int tracks = test::IndexOf(NodeType::AudioIn, test::ControlById(NodeType::AudioIn, "##track"));

    // Live: no track to pick.
    ui.Frame(context, id);
    CHECK(context.edits.empty());
    CHECK(context.inputRows.empty());
    CHECK(context.tooltips.end() == std::ranges::find_if(context.tooltips, [](const auto& t) { return t.starts_with("The timeline track"); }));

    ui.Frame(context, id, sources);
    ui.Click(context, id, test::HeadlessUi::PopupRow(1), sources);
    CHECK(model::ParamsOf<AudioInParams>(scene.Node(id)).source == AudioSource::Track);
    CHECK(context.LastEdit() == "Change Audio In Source");

    ui.Frame(context, id, tracks);
    ui.Click(context, id, test::HeadlessUi::PopupRow(2), tracks); // All tracks, Drums, Pad
    CHECK(model::ParamsOf<AudioInParams>(scene.Node(id)).track == "track-2");
    CHECK(context.LastEdit() == "Change Audio In Track");

    REQUIRE(app::Ui(NodeType::AudioIn).addItems.size() == 1);
    CHECK(std::string(app::Ui(NodeType::AudioIn).addItems[0].label) == "Audio In");
}

// A lane renders a scene's presets in order: an earlier preset's frame feeds a later one's inputs.
#include "gl/TestLane.hpp"

#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>
#include <array>

using namespace gv;
using namespace gv::engine;
using namespace gv::test;

namespace {

/// The plan of a scene where `upstream` feeds the top preset's `layer`.
auto Chained(const std::string& upstream, model::PresetLayer layer) -> LanePlan
{
    LanePlan plan;
    plan.chain.push_back({"upstream", upstream, {}, {}, "scene/upstream"});
    plan.feeds.push_back({layer, {}, 0});
    plan.audio = "scene/top";
    return plan;
}

/// A branch that starts at ISF generator `fixture` (node "generator") and feeds `layer`.
auto Generated(const std::string& fixture, model::PresetLayer layer) -> VideoBranch
{
    const std::string path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/" + fixture;
    VideoStep step;
    step.isf = IsfStep{"generator", path, model::IsfFileAt(path).shader, {}, 1};
    REQUIRE(step.isf->shader != nullptr);
    return {{step}, layer, {}};
}

} // namespace

TEST_CASE("preset chain: a generator feeds a preset's feedback or on top, with no video")
{
    REQUIRE_GL();
    TestLane lane;

    // The gradient's centre is about half red, half green, no blue. Through the feedback the preset brightens it.
    LanePlan feedback;
    feedback.branches.push_back(Generated("gradient.fs", model::PresetLayer::Feedback));
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", feedback).ok);
    const auto fed = lane.CentreOf(1);
    CHECK(fed[0] > 90);
    CHECK(fed[1] > 90);
    CHECK(fed[2] < 50);

    // On top, it's drawn as it is over the preset's frame.
    LanePlan onTop;
    onTop.branches.push_back(Generated("gradient.fs", model::PresetLayer::OnTop));
    REQUIRE(lane.Prepare(2, kPresets + "feedback.milk", onTop).ok);
    const auto over = lane.CentreOf(2);
    for (int channel : {0, 1})
    {
        CHECK(over[channel] > 110);
        CHECK(over[channel] < 150);
    }
    CHECK(over[2] < 50);
}

TEST_CASE("preset chain: a generator feeding two inputs moves on once per frame, and starts over on entry")
{
    REQUIRE_GL();
    TestLane lane;

    LanePlan plan;
    plan.branches.push_back(Generated("frame_count.fs", model::PresetLayer::Feedback));
    plan.branches.push_back(Generated("frame_count.fs", model::PresetLayer::OnTop));
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", plan).ok);
    // Six ticks: its last frame is its sixth (FRAMEINDEX 5, red 80), not its twelfth (176).
    const auto first = lane.CentreOf(1);
    CHECK(first[0] > 64);
    CHECK(first[0] < 96);

    // A second entry, a while later: frames and TIME start again from 0.
    std::this_thread::sleep_for(std::chrono::milliseconds(1200));
    REQUIRE(lane.Prepare(2, kPresets + "feedback.milk", plan).ok);
    const auto again = lane.CentreOf(2);
    CHECK(again[0] > 64);
    CHECK(again[0] < 96);
    CHECK(again[1] < 200); // TIME well under the second slept
}

TEST_CASE("preset chain: B's frame shows A's picture through its feedback input")
{
    REQUIRE_GL();
    TestLane lane;

    // B alone draws nothing of its own: black.
    const LaneEvent alone = lane.Prepare(1, kPresets + "feedback.milk", {});
    REQUIRE(alone.ok);
    const auto black = lane.CentreOf(1);
    CHECK(black[0] < 40);

    // Red A into B's feedback: B's frame is A's red.
    const LaneEvent chained = lane.Prepare(2, kPresets + "feedback.milk", Chained(kPresets + "red.milk", model::PresetLayer::Feedback));
    REQUIRE(chained.ok);
    const auto red = lane.CentreOf(2);
    CHECK(red[0] > 200);
    CHECK(red[1] < 40);
    CHECK(red[2] < 40);

    // An edit chaining A into the hosted B loads A there.
    lane.lane->SetPlan(1, Chained(kPresets + "red.milk", model::PresetLayer::Feedback));
    CHECK(lane.CentreOf(1)[0] > 200);
}

TEST_CASE("preset chain: a scene is prepared once all its presets loaded, and fails if one of them can't")
{
    REQUIRE_GL();
    TestLane lane;

    const std::string missing = kPresets + "not-there.milk";
    const LaneEvent failed = lane.Prepare(1, kPresets + "feedback.milk", Chained(missing, model::PresetLayer::Feedback));
    CHECK_FALSE(failed.ok);
    CHECK(failed.presetPath == missing); // the error is the chained preset's, on its node
    CHECK(failed.node == "upstream");
    CHECK_FALSE(failed.error.empty());

    // Each instance is reported once, whole: never as ready before its chained preset is.
    const LaneEvent ok = lane.Prepare(2, kPresets + "feedback.milk", Chained(kPresets + "red.milk", model::PresetLayer::OnTop));
    CHECK(ok.ok);
    std::lock_guard<std::mutex> lock(lane.mutex);
    CHECK(std::count_if(lane.events.begin(), lane.events.end(), [](const LaneEvent& event) { return event.type == LaneEvent::Type::Prepared; }) == 2);
}

namespace {

/// One built-in effect as a step of its own.
auto Effect(model::NodeType type, float a, float b = 0.f, bool flag = false) -> VideoStep
{
    return {{{type, a, b, flag}}};
}

} // namespace

TEST_CASE("effects on a preset: a red preset through saturation 0 onto the viewport is grey")
{
    REQUIRE_GL();
    TestLane lane;

    LanePlan plan;
    plan.after = {Effect(model::NodeType::Saturation, 0.f)};
    REQUIRE(lane.Prepare(1, kPresets + "red.milk", plan).ok);
    const auto grey = lane.CentreOf(1);
    for (int channel : {0, 1, 2}) // red's luma: 0.299
    {
        CHECK(grey[channel] > 70);
        CHECK(grey[channel] < 82);
    }

    // An ISF filter works there too: red, inverted, is cyan.
    const std::string path = std::string(GV_TEST_FIXTURES_DIR) + "/isf/invert.fs";
    VideoStep invert;
    invert.isf = IsfStep{"invert", path, model::IsfFileAt(path).shader, {{"amount", {1.f}}}, 1};
    REQUIRE(invert.isf->shader != nullptr);
    plan.after = {invert};
    REQUIRE(lane.Prepare(2, kPresets + "red.milk", plan).ok);
    const auto cyan = lane.CentreOf(2);
    INFO("cyan " << int(cyan[0]) << " " << int(cyan[1]) << " " << int(cyan[2]));
    CHECK(cyan[0] < 40);
    CHECK(cyan[1] > 215);
    CHECK(cyan[2] > 215);
}

TEST_CASE("effects on a preset: A's frame through contrast feeds B, and a luma gate cuts it from B's on-top layer")
{
    REQUIRE_GL();
    TestLane lane;

    // Contrast 0.5 pulls red (1, 0, 0) halfway to grey: (0.75, 0.25, 0.25), on top of B's black.
    LanePlan contrast = Chained(kPresets + "red.milk", model::PresetLayer::OnTop);
    contrast.feeds[0].steps = {Effect(model::NodeType::Contrast, 0.5f)};
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", contrast).ok);
    const auto softer = lane.CentreOf(1);
    INFO("softer " << int(softer[0]) << " " << int(softer[1]) << " " << int(softer[2]));
    CHECK(softer[0] > 180);
    CHECK(softer[0] < 200);
    for (int channel : {1, 2})
    {
        CHECK(softer[channel] > 56);
        CHECK(softer[channel] < 72);
    }

    // Red is dark (luma 0.3): a gate at 0.5 cuts all of it from B's on-top layer, one at 0.2 keeps it.
    LanePlan gated = Chained(kPresets + "red.milk", model::PresetLayer::OnTop);
    gated.feeds[0].steps = {Effect(model::NodeType::LumaGate, 0.5f)};
    REQUIRE(lane.Prepare(2, kPresets + "feedback.milk", gated).ok);
    CHECK(lane.CentreOf(2)[0] < 40);
    gated.feeds[0].steps = {Effect(model::NodeType::LumaGate, 0.2f)};
    REQUIRE(lane.Prepare(3, kPresets + "feedback.milk", gated).ok);
    CHECK(lane.CentreOf(3)[0] > 200);
}

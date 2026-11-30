// A lane renders a scene's presets in order: an earlier preset's frame feeds a later one's inputs.
#include "gl/TestLane.hpp"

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

} // namespace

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
    CHECK(failed.presetPath == missing); // the error is the chained preset's
    CHECK_FALSE(failed.error.empty());

    // Each instance is reported once, whole: never as ready before its chained preset is.
    const LaneEvent ok = lane.Prepare(2, kPresets + "feedback.milk", Chained(kPresets + "red.milk", model::PresetLayer::OnTop));
    CHECK(ok.ok);
    std::lock_guard<std::mutex> lock(lane.mutex);
    CHECK(std::count_if(lane.events.begin(), lane.events.end(), [](const LaneEvent& event) { return event.type == LaneEvent::Type::Prepared; }) == 2);
}

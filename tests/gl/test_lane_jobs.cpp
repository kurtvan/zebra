// A lane whose live frame takes longer than the tick interval (a heavy preset) still applies edits and
// releases between frames, while preparation work keeps waiting for the ticks.
#include "gl/ColourVideos.hpp"
#include "gl/TestLane.hpp"

#include <atomic>

using namespace gv;
using namespace gv::engine;
using namespace gv::test;

namespace {

/// Ticks the lane every 2 ms, so a tick is always pending when a slow frame finishes.
struct Ticker
{
    Lane& lane;
    std::atomic<bool> running{true};
    std::thread thread;

    explicit Ticker(Lane& lane)
        : lane(lane)
        , thread([this] {
            for (long long tick = 0; running; ++tick)
            {
                this->lane.Tick({}, tick, {});
                std::this_thread::sleep_for(std::chrono::milliseconds(2));
            }
        })
    {
    }
    ~Ticker()
    {
        Stop();
    }
    void Stop()
    {
        running = false;
        if (thread.joinable())
            thread.join();
    }
};

/// Waits for the lane's next `count` published frames and returns the centre pixel of the last one.
auto NextFrames(Lane& lane, int count) -> std::array<std::uint8_t, 4>
{
    PublishedFrame last;
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(10);
    for (int taken = 0; taken < count && std::chrono::steady_clock::now() < until;)
    {
        PublishedFrame frame = lane.TakeLatest();
        if (frame.tick < 0)
        {
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
            continue;
        }
        if (last.fence != nullptr)
            glDeleteSync(last.fence);
        last = frame;
        ++taken;
    }
    REQUIRE(last.fence != nullptr);
    return CentrePixel(last.texture, last.fence);
}

/// Red chained into the top preset's feedback input: the frame turns red.
auto RedPlan() -> LanePlan
{
    LanePlan plan;
    plan.chain.push_back({"upstream", kPresets + "red.milk", {}, {}, "scene/upstream"});
    plan.feeds.push_back({model::PresetLayer::Feedback, {}, 0});
    plan.audio = "scene/top";
    return plan;
}

} // namespace

TEST_CASE("lane jobs: with frames slower than the ticks, an edit applies within a couple of frames and releases still run")
{
    REQUIRE_GL();
    TestLane lane;
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", {}).ok);
    REQUIRE(lane.Prepare(2, kPresets + "red.milk", {}).ok);
    lane.lane->SetLive(1);
    lane.lane->SetTickDelayForTests(30); // about twice the 60 fps tick interval
    Ticker ticker(*lane.lane);

    CHECK(NextFrames(*lane.lane, 2)[0] < 40); // black: nothing in its feedback yet

    lane.lane->SetPlan(1, RedPlan());
    lane.lane->Release(2);
    CHECK(NextFrames(*lane.lane, 3)[0] > 200);
    CHECK(lane.lane->QueuedJobs() == 0); // the release ran too
}

TEST_CASE("lane jobs: several edits of one instance waiting for a frame apply only the last one")
{
    REQUIRE_GL();
    TestLane lane;
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", {}).ok);
    REQUIRE(lane.Prepare(2, kPresets + "feedback.milk", {}).ok);
    lane.lane->SetLive(1);
    lane.lane->SetTickDelayForTests(400);
    lane.lane->Tick({}, 0, {});
    std::this_thread::sleep_for(std::chrono::milliseconds(100)); // the lane is busy with that frame

    lane.lane->SetPlan(1, {});
    lane.lane->SetPlan(2, {});
    lane.lane->SetPlan(1, RedPlan());
    lane.lane->SetPlan(1, LanePlan{}); // superseded below
    lane.lane->SetPlan(1, RedPlan());
    CHECK(lane.lane->QueuedJobs() == 2); // one per instance

    lane.lane->SetTickDelayForTests(0);
    CHECK(lane.CentreOf(1)[0] > 200);
}

TEST_CASE("lane jobs: a preparation never runs while a tick is waiting")
{
    REQUIRE_GL();
    TestLane lane;
    REQUIRE(lane.Prepare(1, kPresets + "feedback.milk", {}).ok);
    lane.lane->SetLive(1);
    lane.lane->SetTickDelayForTests(20);
    {
        Ticker ticker(*lane.lane);
        NextFrames(*lane.lane, 1); // ticking: a tick is now always pending
        lane.lane->Prepare(2, 0, kPresets + "red.milk", {}, true);
        std::this_thread::sleep_for(std::chrono::milliseconds(300));
        CHECK_FALSE(lane.Prepared(2));
        CHECK(lane.lane->QueuedJobs() == 1);
    }
    // Once the ticks stop, it's prepared.
    std::unique_lock<std::mutex> lock(lane.mutex);
    lane.changed.wait_for(lock, std::chrono::seconds(20), [&] {
        return std::any_of(lane.events.begin(), lane.events.end(), [](const LaneEvent& event) { return event.instance == 2; });
    });
    lock.unlock();
    CHECK(lane.Prepared(2));
}

TEST_CASE("lane jobs: a tick with the old plan's videos isn't drawn with the new plan")
{
    REQUIRE_GL();
    const auto planOf = [](const std::string& node) {
        LanePlan plan;
        plan.picture = true;
        plan.videoNodes = {node};
        plan.branches.push_back({.source = node});
        return plan;
    };
    ColourVideos videos;
    const VideoFrame red = videos.FrameFor({.path = "red"});
    const VideoFrame green = videos.FrameFor({.path = "green"});

    TestLane lane;
    REQUIRE(lane.Prepare(1, "", planOf("a")).ok);
    lane.lane->SetLive(1);
    lane.lane->SetTickDelayForTests(200);
    lane.lane->Tick({}, 0, {{"a", red}});
    std::this_thread::sleep_for(std::chrono::milliseconds(50)); // the lane is busy with that frame

    lane.lane->Tick({}, 1, {{"a", red}});
    lane.lane->SetPlan(1, planOf("b"));
    std::this_thread::sleep_for(std::chrono::milliseconds(600));
    const PublishedFrame before = lane.lane->TakeLatest();
    CHECK(before.tick == 0);
    CHECK(CentrePixel(before.texture, before.fence)[0] > 200);

    lane.lane->Tick({}, 2, {{"b", green}});
    CHECK(NextFrames(*lane.lane, 1)[1] > 200);
}

// A lane renders a scene's presets in order: an earlier preset's frame feeds a later one's inputs.
#include "gl/GlTestContext.hpp"

#include "engine/Lane.hpp"
#include "model/nodes/IsfShaderNode.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <mutex>
#include <thread>

using namespace gv;
using namespace gv::engine;

namespace {

const std::string kPresets = std::string(GV_TEST_FIXTURES_DIR) + "/presets/";
constexpr int kSize = 64;

/// A lane on its own hidden window, its context sharing with the test's, and the events it reports.
struct TestLane
{
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<LaneEvent> events;
    std::unique_ptr<Lane> lane;

    TestLane()
    {
        auto& test = test::Context();
        SDL_GL_MakeCurrent(test.window, test.context);
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
        SDL_Window* window = SDL_CreateWindow("gv_lane", 0, 0, kSize, kSize, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        SDL_GLContext context = SDL_GL_CreateContext(window);
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
        SDL_GL_MakeCurrent(test.window, test.context); // the lane makes its own current on its thread
        lane = std::make_unique<Lane>(0, window, context, [this](LaneEvent event) {
            std::lock_guard<std::mutex> lock(mutex);
            events.push_back(std::move(event));
            changed.notify_all();
        });
        lane->Configure(kSize, kSize, {});
        while (lane->QueuedJobs() > 0) // taken: anything pushed later runs after it (a priority prepare would jump it)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    /// Prepares `instance` and waits for its one Prepared event.
    auto Prepare(InstanceId instance, const std::string& preset, LanePlan plan) -> LaneEvent
    {
        lane->Prepare(instance, 0, preset, std::move(plan), true);
        std::unique_lock<std::mutex> lock(mutex);
        auto prepared = [&] {
            return std::find_if(events.begin(), events.end(), [&](const LaneEvent& event) {
                return event.type == LaneEvent::Type::Prepared && event.instance == instance;
            });
        };
        changed.wait_for(lock, std::chrono::seconds(20), [&] { return prepared() != events.end(); });
        REQUIRE(prepared() != events.end());
        return *prepared();
    }

    /// Renders `instance` live for a few ticks and returns the centre pixel of its last frame.
    auto CentreOf(InstanceId instance) -> std::array<std::uint8_t, 4>
    {
        lane->SetLive(instance);
        PublishedFrame frame;
        for (long long tick = 0; tick < 6; ++tick)
        {
            lane->Tick({}, tick, {});
            const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
            PublishedFrame taken;
            while (taken.tick != tick && std::chrono::steady_clock::now() < until)
            {
                taken = lane->TakeLatest();
                if (taken.tick < 0)
                    std::this_thread::sleep_for(std::chrono::milliseconds(1));
                else if (taken.tick != tick && taken.fence != nullptr)
                    glDeleteSync(taken.fence);
            }
            REQUIRE(taken.tick == tick);
            if (frame.fence != nullptr)
                glDeleteSync(frame.fence);
            frame = taken;
        }
        glWaitSync(frame.fence, 0, GL_TIMEOUT_IGNORED);
        glDeleteSync(frame.fence);
        GLuint fbo = 0;
        glGenFramebuffers(1, &fbo);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, frame.texture, 0);
        std::array<std::uint8_t, 4> pixel{};
        glReadPixels(kSize / 2, kSize / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        glDeleteFramebuffers(1, &fbo);
        return pixel;
    }
};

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
    CHECK(failed.presetPath == missing); // the error is the chained preset's
    CHECK_FALSE(failed.error.empty());

    // Each instance is reported once, whole: never as ready before its chained preset is.
    const LaneEvent ok = lane.Prepare(2, kPresets + "feedback.milk", Chained(kPresets + "red.milk", model::PresetLayer::OnTop));
    CHECK(ok.ok);
    std::lock_guard<std::mutex> lock(lane.mutex);
    CHECK(std::count_if(lane.events.begin(), lane.events.end(), [](const LaneEvent& event) { return event.type == LaneEvent::Type::Prepared; }) == 2);
}

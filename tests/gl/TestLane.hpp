#pragma once

// A lane for the GL tests, on its own hidden window, with the events it reports.

#include "gl/GlTestContext.hpp"

#include "engine/Lane.hpp"

#include <algorithm>
#include <array>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

namespace gv::test {

inline const std::string kPresets = std::string(GV_TEST_FIXTURES_DIR) + "/presets/";
constexpr int kLaneSize = 64;

/// The centre pixel of `texture` (kLaneSize square), once `fence` (taken here) is signalled.
inline auto CentrePixel(GLuint texture, GLsync fence) -> std::array<std::uint8_t, 4>
{
    glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);
    glDeleteSync(fence);
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    std::array<std::uint8_t, 4> pixel{};
    glReadPixels(kLaneSize / 2, kLaneSize / 2, 1, 1, GL_RGBA, GL_UNSIGNED_BYTE, pixel.data());
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glDeleteFramebuffers(1, &fbo);
    return pixel;
}

/// A lane on its own hidden window, its context sharing with the test's, and the events it reports.
struct TestLane
{
    std::mutex mutex;
    std::condition_variable changed;
    std::vector<engine::LaneEvent> events;
    /// The small pictures of nodes it copies, when a test asks for some.
    std::shared_ptr<engine::NodePictures> pictures = std::make_shared<engine::NodePictures>();
    std::unique_ptr<engine::Lane> lane;

    /// A lane rendering at `width` x `height` (the canvas size).
    explicit TestLane(int width = kLaneSize, int height = kLaneSize)
    {
        auto& test = Context();
        SDL_GL_MakeCurrent(test.window, test.context);
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
        SDL_Window* window = SDL_CreateWindow("gv_lane", 0, 0, kLaneSize, kLaneSize, SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN);
        SDL_GLContext context = SDL_GL_CreateContext(window);
        SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 0);
        SDL_GL_MakeCurrent(test.window, test.context); // the lane makes its own current on its thread
        const auto keepEvent = [this](engine::LaneEvent event) {
            std::lock_guard<std::mutex> lock(mutex);
            events.push_back(std::move(event));
            changed.notify_all();
        };
        lane = std::make_unique<engine::Lane>(0, window, context, keepEvent,
                                              std::make_shared<engine::ImageTextures>(), pictures);
        lane->Configure(width, height, {});
        while (lane->QueuedJobs() > 0) // taken: anything pushed later runs after it (a priority prepare would jump it)
            std::this_thread::sleep_for(std::chrono::milliseconds(1));
    }

    ~TestLane()
    {
        lane.reset(); // joins its thread, so nothing draws into the pictures any more
        pictures->DeleteTextures();
    }

    /// Whether `instance` was reported prepared.
    auto Prepared(engine::InstanceId instance) -> bool
    {
        std::lock_guard<std::mutex> lock(mutex);
        return std::any_of(events.begin(), events.end(), [&](const engine::LaneEvent& event) {
            return event.type == engine::LaneEvent::Type::Prepared && event.instance == instance;
        });
    }

    /// Prepares `instance` and waits for its one Prepared event.
    auto Prepare(engine::InstanceId instance, const std::string& preset, engine::LanePlan plan) -> engine::LaneEvent
    {
        lane->Prepare(instance, 0, preset, std::move(plan), true);
        std::unique_lock<std::mutex> lock(mutex);
        auto prepared = [&] {
            return std::find_if(events.begin(), events.end(), [&](const engine::LaneEvent& event) {
                return event.type == engine::LaneEvent::Type::Prepared && event.instance == instance;
            });
        };
        changed.wait_for(lock, std::chrono::seconds(20), [&] { return prepared() != events.end(); });
        REQUIRE(prepared() != events.end());
        return *prepared();
    }

    /// Renders tick `tick` of the live instance at engine-clock `seconds` and waits for its frame
    /// (its fence is the caller's).
    auto FrameOfTick(long long tick, double seconds = 0.0, const model::SignalValues& signals = {})
        -> engine::PublishedFrame
    {
        lane->Tick({}, tick, {}, signals, seconds);
        const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(5);
        engine::PublishedFrame taken;

        while (taken.tick != tick && std::chrono::steady_clock::now() < until)
        {
            taken = lane->TakeLatest();

            if (taken.tick < 0)
                std::this_thread::sleep_for(std::chrono::milliseconds(1));
            else if (taken.tick != tick && taken.fence != nullptr)
                glDeleteSync(taken.fence);
        }

        REQUIRE(taken.tick == tick);
        return taken;
    }

    /// Renders `instance` live for a few ticks at engine-clock `seconds` and returns its last frame
    /// (its fence is the caller's).
    auto LastFrame(engine::InstanceId instance,
                   double seconds = 0.0,
                   const model::SignalValues& signals = {}) -> engine::PublishedFrame
    {
        lane->SetLive(instance);
        engine::PublishedFrame frame;

        for (long long tick = 0; tick < 6; ++tick)
        {
            if (frame.fence != nullptr)
                glDeleteSync(frame.fence);

            frame = FrameOfTick(tick, seconds, signals);
        }

        return frame;
    }

    /// Renders `instance` live for a few ticks at engine-clock `seconds` and returns the centre pixel of its last frame.
    auto CentreOf(engine::InstanceId instance, double seconds = 0.0, const model::SignalValues& signals = {}) -> std::array<std::uint8_t, 4>
    {
        const auto frame = LastFrame(instance, seconds, signals);
        return CentrePixel(frame.texture, frame.fence);
    }
};

} // namespace gv::test

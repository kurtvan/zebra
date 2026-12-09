// What Lane's files (Lane*.cpp) share: the log category, timing, the plan queries that say what a scene
// draws, and copying between framebuffers. Internal to the lane: only src/engine/Lane*.cpp include it.

#pragma once

#include "engine/Lane.hpp"

#include <algorithm>
#include <chrono>

namespace gv::engine {

inline constexpr const char* kLogCategory = "lane";

using Clock = std::chrono::steady_clock;

inline auto MillisecondsSince(Clock::time_point start) -> double
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

/// The steps of every picture `plan` draws: the video branches of its top preset (or picture) and of the presets
/// chained into it, the effects on chained presets' frames, and those on the way to the viewport.
inline auto AllSteps(const LanePlan& plan) -> std::vector<const std::vector<VideoStep>*>
{
    std::vector<const std::vector<VideoStep>*> all;
    auto add = [&](const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds) {
        for (const auto& branch : branches)
            all.push_back(&branch.steps);
        for (const auto& feed : feeds)
            all.push_back(&feed.steps);
    };
    add(plan.branches, plan.feeds);
    for (const auto& step : plan.chain)
        add(step.branches, step.feeds);
    all.push_back(&plan.after);
    return all;
}

inline auto DrawsVideo(const LanePlan& plan) -> bool
{
    return !plan.branches.empty() || std::any_of(plan.chain.begin(), plan.chain.end(), [](const LaneStep& step) { return !step.branches.empty(); });
}

/// True if one of `steps` draws an ISF shader for which `match` is true.
template <typename Match>
inline auto DrawsIsf(const std::vector<VideoStep>& steps, Match match) -> bool
{
    return std::any_of(steps.begin(), steps.end(), [&](const VideoStep& step) { return step.isf && match(*step.isf); });
}

/// True if `plan` draws ISF, Camera or Draw field node `node`.
inline auto DrawsNode(const LanePlan& plan, const std::string& node) -> bool
{
    const auto all = AllSteps(plan);
    return std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
        return DrawsIsf(*steps, [&](const IsfStep& isf) { return isf.node == node; }) ||
               std::any_of(steps->begin(), steps->end(), [&](const VideoStep& step) { return (step.camera && step.camera->node == node) || (step.field && step.field->node == node); });
    });
}

/// Copies all of `from` into all of `to` (1:1 when the sizes match).
inline void Blit(GLuint from, int fromWidth, int fromHeight, GLuint to, int toWidth, int toHeight, bool flip)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
    glBlitFramebuffer(0, 0, fromWidth, fromHeight, 0, flip ? toHeight : 0, toWidth, flip ? 0 : toHeight, GL_COLOR_BUFFER_BIT,
                      fromWidth == toWidth && fromHeight == toHeight ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine

// What Lane's files (Lane*.cpp) share: the log category, timing, the plan queries that say what a
// scene draws, and copying between framebuffers. Internal to the lane: only src/engine/Lane*.cpp
// include it.

#pragma once

#include "common/Profiler.hpp"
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

/// Adds `steps` to `all`, then the paths into their other picture inputs, and theirs.
inline void AddStepsAndImageBranches(std::vector<const std::vector<VideoStep>*>& all,
                                     const std::vector<VideoStep>& steps)
{
    all.push_back(&steps);

    for (const auto& step : steps)
    {
        for (const auto& branch : ImageBranches(step))
            AddStepsAndImageBranches(all, branch.steps);
    }
}

/// The steps of every picture `plan` draws: the video branches of its top preset (or picture) and
/// of the presets chained into it, the effects on chained presets' frames, those on the way to
/// the viewport, what its Feedback nodes keep, and the paths into the other picture inputs of the
/// steps among them.
inline auto AllSteps(const LanePlan& plan) -> std::vector<const std::vector<VideoStep>*>
{
    std::vector<const std::vector<VideoStep>*> all;

    auto add = [&](const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds) {
        for (const auto& branch : branches)
            AddStepsAndImageBranches(all, branch.steps);

        for (const auto& feed : feeds)
            AddStepsAndImageBranches(all, feed.steps);
    };

    add(plan.branches, plan.feeds);

    for (const auto& step : plan.chain)
        add(step.branches, step.feeds);

    AddStepsAndImageBranches(all, plan.after);

    for (const auto& branch : plan.kept)
        AddStepsAndImageBranches(all, branch.steps);

    return all;
}

/// After a frame: what its Feedback nodes were given is the last frame's from now on.
inline void EndFrameOfKept(IsfNodeBuffers& buffers)
{
    for (auto& [node, kept] : buffers.kept)
        kept.EndFrame();
}

/// True if one of `steps` draws an ISF shader for which `match` is true.
template<typename Match>
inline auto DrawsIsf(const std::vector<VideoStep>& steps, Match match) -> bool
{
    return std::any_of(steps.begin(), steps.end(),
                       [&](const VideoStep& step) { return step.isf && match(*step.isf); });
}

/// True if one of `steps` is Camera, Draw field, Text or Push picture node `node`.
inline auto DrawsWithOwnBuffers(const std::vector<VideoStep>& steps, const std::string& node)
    -> bool
{
    return std::any_of(steps.begin(), steps.end(), [&](const VideoStep& step) {
        const bool isCamera = step.camera && step.camera->node == node;
        const bool isField = step.field && step.field->node == node;
        const bool isText = step.text && step.text->node == node;
        const bool isPush = step.push && step.push->node == node;
        return isCamera || isField || isText || isPush;
    });
}

/// True if a Camera among `steps` sees Particles node `node`.
inline auto SeesParticles(const std::vector<VideoStep>& steps, const std::string& node) -> bool
{
    const auto isIt = [&](const scene3d::DrawnObject& object) {
        return object.particles && object.nodeId == node;
    };

    return std::any_of(steps.begin(), steps.end(), [&](const VideoStep& step) {
        return step.camera && std::ranges::any_of(step.camera->scene.objects, isIt);
    });
}

/// True if `plan` draws ISF, Camera, Draw field, Particles, Text or Push picture node `node`.
inline auto DrawsNode(const LanePlan& plan, const std::string& node) -> bool
{
    const auto all = AllSteps(plan);

    return std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
        const bool drawsIsfNode =
            DrawsIsf(*steps, [&](const IsfStep& isf) { return isf.node == node; });
        return drawsIsfNode || DrawsWithOwnBuffers(*steps, node) || SeesParticles(*steps, node);
    });
}

/// Has the letters of the Texts that wait for a cut drawn on other threads where they aren't yet,
/// after an edit or a new canvas size. Never holds up the frame.
inline void KeepWaitingLettersReady(const LanePlan& plan, IsfNodeBuffers& buffers, int width)
{
    for (const TextStep& text : plan.waitingTexts)
        buffers.texts[text.node].KeepLettersReady(text.look, width);
}

/// Copies all of `from` into all of `to` (1:1 when the sizes match).
inline void
Blit(GLuint from, int fromWidth, int fromHeight, GLuint to, int toWidth, int toHeight, bool flip)
{
    const bool sameSize = fromWidth == toWidth && fromHeight == toHeight;
    const GLenum filter = sameSize ? GL_NEAREST : GL_LINEAR;
    const int toBottom = flip ? toHeight : 0;
    const int toTop = flip ? 0 : toHeight;

    glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
    glBlitFramebuffer(0, 0, fromWidth, fromHeight, 0, toBottom, toWidth, toTop, GL_COLOR_BUFFER_BIT,
                      filter);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace gv::engine

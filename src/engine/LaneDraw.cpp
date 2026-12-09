// Drawing on a lane: a scene's chain of presets, each with its video branches and the frames fed into it,
// pictures with no preset, effect steps, and the lane's render targets.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

void CreateTarget(GLuint texture, GLuint fbo, int width, int height)
{
    glBindTexture(GL_TEXTURE_2D, texture);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, width, height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace

void Lane::DrawPicture(const LanePlan& plan, GLuint video, const model::SignalValues& signals, IsfNodeBuffers& buffers, GLuint fbo)
{
    if (plan.branches.empty())
    {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
    DrawSteps(video, plan.branches.front().steps, signals, buffers, fbo, false);
}

void Lane::DrawSteps(GLuint input, const std::vector<VideoStep>& steps, const model::SignalValues& signals, IsfNodeBuffers& buffers,
                     GLuint fbo, bool frame)
{
    const RenderTarget picture = BranchTarget(m_branchTargets, 0);
    const RenderTarget scratch = BranchTarget(m_branchScratch, 0);
    if (HasModulations(steps))
        m_chain->DrawPicture(input, Modulated(steps, signals, &m_drawnSignals), m_programs, buffers, m_isfClock, picture, scratch, fbo, m_width,
                             m_height, frame);
    else
        m_chain->DrawPicture(input, steps, m_programs, buffers, m_isfClock, picture, scratch, fbo, m_width, m_height, frame);
}

auto Lane::RunSteps(GLuint input, const std::vector<VideoStep>& steps, size_t index, const model::SignalValues& signals,
                    IsfNodeBuffers& buffers, bool frame) -> RenderTarget
{
    const RenderTarget picture = BranchTarget(m_branchTargets, index);
    const bool ping = std::any_of(steps.begin(), steps.end(), [](const VideoStep& step) { return step.isf || step.camera || step.field; });
    const RenderTarget scratch = ping ? BranchTarget(m_branchScratch, index) : RenderTarget{};
    if (HasModulations(steps))
        m_chain->RunSteps(input, Modulated(steps, signals, &m_drawnSignals), m_programs, buffers, m_isfClock, picture, scratch, m_width, m_height,
                          frame);
    else
        m_chain->RunSteps(input, steps, m_programs, buffers, m_isfClock, picture, scratch, m_width, m_height, frame);
    return picture;
}

void Lane::RenderPresets(Hosted& hosted, GLuint video, bool warm, const model::SignalValues& signals, GLuint fbo)
{
    const LanePlan& plan = hosted.plan;
    std::vector<GLuint> frames; // the chain's finished frames so far
    for (size_t i = 0; i < hosted.chain.size() && i < plan.chain.size(); ++i)
    {
        const LaneStep& step = plan.chain[i];
        const RenderTarget target = BranchTarget(m_stepTargets, i);
        DrawPreset(hosted.chain[i].handle, step.branches, step.feeds, frames, video, warm ? nullptr : &hosted.chain[i].textures,
                   hosted.buffers, signals, target.fbo);
        frames.push_back(target.texture);
    }
    if (plan.after.empty())
    {
        DrawPreset(hosted.handle, plan.branches, plan.feeds, frames, video, warm ? nullptr : &hosted.textures, hosted.buffers, signals, fbo);
        return;
    }
    // Effects on the way to the viewport: the top preset's frame goes through them, over black, into `fbo`.
    const RenderTarget top = BranchTarget(m_stepTargets, plan.chain.size());
    DrawPreset(hosted.handle, plan.branches, plan.feeds, frames, video, warm ? nullptr : &hosted.textures, hosted.buffers, signals, top.fbo);
    DrawSteps(top.texture, plan.after, signals, hosted.buffers, fbo, true);
}

void Lane::DrawPreset(projectm_handle instance, const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds,
                      const std::vector<GLuint>& frames, GLuint video, TextureOverrides* overrides, IsfNodeBuffers& buffers,
                      const model::SignalValues& signals, GLuint fbo)
{
    if (instance == nullptr)
    {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glClearColor(0.f, 0.f, 0.f, 1.f);
        glClear(GL_COLOR_BUFFER_BIT);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
        return;
    }
    const std::vector<GLuint> onTop = RunBranches(instance, branches, feeds, frames, video, overrides, buffers, signals);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, m_width, m_height);
    RenderPresetFrame(instance, fbo, m_presetClock.FrameTime(instance, ClockSeconds()));
    // On top: over the finished frame (not fed back; the feedback layer is).
    if (!onTop.empty())
    {
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, m_width, m_height);
        for (GLuint texture : onTop)
            m_chain->Composite(texture);
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

auto Lane::RunBranches(projectm_handle instance, const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds,
                       const std::vector<GLuint>& frames, GLuint video, TextureOverrides* overrides, IsfNodeBuffers& buffers,
                       const model::SignalValues& signals) -> std::vector<GLuint>
{
    GLuint feedback = 0;
    GLuint beforeComposite = 0;
    std::vector<GLuint> onTop;
    // A picture (a video branch's, or an earlier preset's frame) into one of the preset's inputs.
    auto feed = [&](model::PresetLayer layer, const std::string& textureName, GLuint texture, GLuint fbo) {
        switch (layer)
        {
            case model::PresetLayer::Feedback: feedback = texture; break;
            case model::PresetLayer::BeforeComposite: beforeComposite = texture; break;
            case model::PresetLayer::OnTop: onTop.push_back(texture); break;
            case model::PresetLayer::Texture:
                // Image rows are stored top first, pictures bottom up: flip so the picture reads as the image would.
                if (TextureOverride* target = overrides != nullptr ? Override(m_renderedLive, instance, textureName, *overrides) : nullptr)
                    Blit(fbo, m_width, m_height, target->fbo, target->width, target->height, true);
                break;
        }
    };
    // A branch a generator starts needs no video, but a working program: without one it feeds nothing.
    auto drawn = [&](const VideoBranch& branch) {
        if (!StartsPicture(branch.steps))
            return video != 0;
        if (branch.steps.front().camera)
            return true;
        if (const auto& field = branch.steps.front().field) // its shader, or its last good one
            return buffers.fields.contains(field->node) && buffers.fields.at(field->node).Ready();
        const auto program = m_programs.find(branch.steps.front().isf->shader);
        return program != m_programs.end() && program->second->Ok();
    };
    for (size_t i = 0; i < branches.size(); ++i)
    {
        const VideoBranch& branch = branches[i];
        if (!drawn(branch) || (branch.layer == model::PresetLayer::Texture && overrides == nullptr))
            continue; // nothing to draw, or a warm-up (blits need no compiling)
        const RenderTarget picture = RunSteps(video, branch.steps, i, signals, buffers, false);
        feed(branch.layer, branch.textureName, picture.texture, picture.fbo);
    }
    for (size_t i = 0; i < feeds.size(); ++i)
    {
        const StepFeed& step = feeds[i];
        if (step.step < 0 || static_cast<size_t>(step.step) >= frames.size())
            continue;
        const auto from = static_cast<size_t>(step.step);
        if (step.steps.empty())
        {
            feed(step.layer, step.textureName, frames[from], m_stepTargets[from].fbo);
            continue;
        }
        if (step.layer == model::PresetLayer::Texture && overrides == nullptr)
            continue; // a warm-up, as above
        // The earlier preset's frame through its effects first, in a target after the branches' own.
        const RenderTarget picture = RunSteps(frames[from], step.steps, branches.size() + i, signals, buffers, true);
        feed(step.layer, step.textureName, picture.texture, picture.fbo);
    }
    projectm_set_layer_texture(instance, PROJECTM_LAYER_FEEDBACK, feedback);
    projectm_set_layer_texture(instance, PROJECTM_LAYER_BEFORE_COMPOSITE, beforeComposite);
    return onTop;
}

auto Lane::BranchTarget(std::vector<RenderTarget>& targets, size_t index) -> RenderTarget
{
    while (targets.size() <= index)
    {
        RenderTarget target;
        glGenTextures(1, &target.texture);
        glGenFramebuffers(1, &target.fbo);
        CreateTarget(target.texture, target.fbo, m_width, m_height);
        targets.push_back(target);
    }
    return targets[index];
}

void Lane::CreateTargets()
{
    glGenTextures(kSlots, m_slotTexture);
    glGenFramebuffers(kSlots, m_slotFbo);
    for (int i = 0; i < kSlots; ++i)
    {
        CreateTarget(m_slotTexture[i], m_slotFbo[i], m_width, m_height);
    }
    glGenTextures(1, &m_scratchTexture);
    glGenFramebuffers(1, &m_scratchFbo);
    CreateTarget(m_scratchTexture, m_scratchFbo, m_width, m_height);
    if (m_timerQuery[0] == 0)
        glGenQueries(kSlots, m_timerQuery);
}

void Lane::DestroyTargets()
{
    if (m_slotFbo[0] != 0)
    {
        glDeleteFramebuffers(kSlots, m_slotFbo);
        glDeleteTextures(kSlots, m_slotTexture);
        glDeleteFramebuffers(1, &m_scratchFbo);
        glDeleteTextures(1, &m_scratchTexture);
        std::fill(std::begin(m_slotFbo), std::end(m_slotFbo), 0u);
        std::fill(std::begin(m_slotTexture), std::end(m_slotTexture), 0u);
        m_scratchFbo = 0;
        m_scratchTexture = 0;
    }
    for (auto* targets : {&m_branchTargets, &m_branchScratch, &m_stepTargets})
    {
        for (auto& target : *targets)
        {
            glDeleteFramebuffers(1, &target.fbo);
            glDeleteTextures(1, &target.texture);
        }
        targets->clear();
    }
}

} // namespace gv::engine

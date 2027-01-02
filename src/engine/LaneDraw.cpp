// Drawing on a lane: a scene's chain of presets, each with its video branches and the frames fed
// into it, pictures with no preset, effect steps, and the lane's render targets.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

void CreateTarget(GLuint texture, GLuint fbo, int width, int height)
{
    SizeTarget({texture, fbo}, width, height);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void ClearToBlack(GLuint fbo)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glClearColor(0.f, 0.f, 0.f, 1.f);
    glClear(GL_COLOR_BUFFER_BIT);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

/// True if `steps` need a second target to ping-pong with: more than one draws, or an ISF shader
/// may first need an opaque copy of its input (VideoChain::RunSteps).
auto NeedsScratch(const std::vector<VideoStep>& steps) -> bool
{
    const auto isShader = [](const VideoStep& step) { return step.isf.has_value(); };

    return steps.size() > 1 || std::ranges::any_of(steps, isShader);
}

} // namespace

void Lane::RenderPresets(Hosted& hosted,
                         const VideoTextures& videos,
                         bool warm,
                         const model::SignalValues& signals,
                         RenderTarget frame)
{
    const LanePlan& plan = hosted.plan;
    const std::vector<GLuint> frames = RenderChainPresets(hosted, videos, warm, signals);

    // Effects on the way to the viewport: the top preset's frame goes through them, over black,
    // into `frame`.
    const bool hasEffects = !plan.after.empty();
    const RenderTarget top = hasEffects ? BranchTarget(m_stepTargets, plan.chain.size()) : frame;
    DrawTopPreset(hosted, videos, warm, signals, frames, top);
    m_chain->AddPresetFrame(top.texture);
    KeepPictures(hosted, signals);

    if (hasEffects)
        DrawSteps(top.texture, plan.after, signals, hosted.buffers, frame.fbo, true);
}

void Lane::KeepPictures(Hosted& hosted, const model::SignalValues& signals)
{
    for (const ImageBranch& kept : hosted.plan.kept)
    {
        if (!HasModulations(kept.steps))
        {
            m_chain->KeepPicture(kept, m_programs, hosted.buffers, m_isfClock, m_width, m_height);
            continue;
        }

        ImageBranch branch = kept;
        branch.steps = Modulated(kept.steps, signals, &m_drawnSignals, m_missedSignals);
        m_chain->KeepPicture(branch, m_programs, hosted.buffers, m_isfClock, m_width, m_height);
    }
}

void Lane::DrawTopPreset(Hosted& hosted,
                         const VideoTextures& videos,
                         bool warm,
                         const model::SignalValues& signals,
                         const std::vector<GLuint>& frames,
                         RenderTarget target)
{
    const LanePlan& plan = hosted.plan;
    TextureOverrides* textures = warm ? nullptr : &hosted.textures;

    DrawPreset(hosted.handle, plan.presetNode, plan.branches, plan.feeds, frames, videos, textures,
               hosted.buffers, signals, target.fbo);
    m_stepPictures->Copy(plan.presetNode, target.texture, PictureAlpha::Opaque, hosted.path);
}

auto Lane::RenderChainPresets(Hosted& hosted,
                              const VideoTextures& videos,
                              bool warm,
                              const model::SignalValues& signals) -> std::vector<GLuint>
{
    const LanePlan& plan = hosted.plan;
    std::vector<GLuint> frames; // the chain's finished frames so far
    m_chain->StartFrame(videos);

    for (size_t i = 0; i < hosted.chain.size() && i < plan.chain.size(); ++i)
    {
        const LaneStep& step = plan.chain[i];
        ChainPreset& preset = hosted.chain[i];
        const RenderTarget target = BranchTarget(m_stepTargets, i);
        TextureOverrides* textures = warm ? nullptr : &preset.textures;

        DrawPreset(preset.handle, step.presetNode, step.branches, step.feeds, frames, videos,
                   textures, hosted.buffers, signals, target.fbo);
        m_stepPictures->Copy(step.presetNode, target.texture, PictureAlpha::Opaque, preset.path);
        frames.push_back(target.texture);
        m_chain->AddPresetFrame(target.texture); // ISF shaders' other image inputs may read it
    }

    return frames;
}

void Lane::DrawPreset(projectm_handle instance,
                      const std::string& presetNode,
                      const std::vector<VideoBranch>& branches,
                      const std::vector<StepFeed>& feeds,
                      const std::vector<GLuint>& frames,
                      const VideoTextures& videos,
                      TextureOverrides* overrides,
                      IsfNodeBuffers& buffers,
                      const model::SignalValues& signals,
                      GLuint fbo)
{
    if (instance == nullptr)
    {
        ClearToBlack(fbo);
        return;
    }

    const std::vector<GLuint> onTop =
        RunBranches(instance, branches, feeds, frames, videos, overrides, buffers, signals);

    profiler::RunInZone("Lane: MilkDrop preset", [&] {
        const NodeCostMeter::Step cost(&m_costs, "Lane step: MilkDrop preset", presetNode);
        glBindFramebuffer(GL_FRAMEBUFFER, fbo);
        glViewport(0, 0, m_width, m_height);
        RenderPresetFrame(instance, fbo, m_presetClock.FrameTime(instance, ClockSeconds()));
    });

    CompositeOnTop(onTop, fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Lane::CompositeOnTop(const std::vector<GLuint>& onTop, GLuint fbo)
{
    if (onTop.empty())
        return;

    GV_ZONE("Lane: composite on top");
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, m_width, m_height);

    for (GLuint texture : onTop)
        m_chain->Composite(texture);
}

auto Lane::RunBranches(projectm_handle instance,
                       const std::vector<VideoBranch>& branches,
                       const std::vector<StepFeed>& feeds,
                       const std::vector<GLuint>& frames,
                       const VideoTextures& videos,
                       TextureOverrides* overrides,
                       IsfNodeBuffers& buffers,
                       const model::SignalValues& signals) -> std::vector<GLuint>
{
    PresetInputs inputs;
    inputs.instance = instance;
    inputs.overrides = overrides;

    DrawVideoBranches(branches, videos, buffers, signals, inputs);
    DrawChainFeeds(feeds, branches.size(), frames, buffers, signals, inputs);

    projectm_set_layer_texture(instance, PROJECTM_LAYER_FEEDBACK, inputs.feedback);
    projectm_set_layer_texture(instance, PROJECTM_LAYER_BEFORE_COMPOSITE, inputs.beforeComposite);
    return inputs.onTop;
}

void Lane::DrawVideoBranches(const std::vector<VideoBranch>& branches,
                             const VideoTextures& videos,
                             IsfNodeBuffers& buffers,
                             const model::SignalValues& signals,
                             PresetInputs& inputs)
{
    for (size_t i = 0; i < branches.size(); ++i)
    {
        const VideoBranch& branch = branches[i];
        const bool drawn = BranchIsDrawn(branch, videos, buffers);
        const bool warmUpTexture =
            branch.layer == model::PresetLayer::Texture && inputs.overrides == nullptr;

        if (!drawn || warmUpTexture)
            continue; // nothing to draw, or a warm-up (blits need no compiling)

        const GLuint video = FrameOf(videos, branch.source);
        const RenderTarget picture = RunSteps(video, branch.steps, i, signals, buffers, false);
        FeedPresetInput(inputs, branch.layer, branch.textureName, picture.texture, picture.fbo);
    }
}

void Lane::DrawChainFeeds(const std::vector<StepFeed>& feeds,
                          size_t firstTarget,
                          const std::vector<GLuint>& frames,
                          IsfNodeBuffers& buffers,
                          const model::SignalValues& signals,
                          PresetInputs& inputs)
{
    for (size_t i = 0; i < feeds.size(); ++i)
    {
        const StepFeed& feed = feeds[i];
        const bool hasFrame = feed.step >= 0 && static_cast<size_t>(feed.step) < frames.size();

        if (!hasFrame)
            continue;

        const auto from = static_cast<size_t>(feed.step);

        if (feed.steps.empty())
        {
            FeedPresetInput(inputs, feed.layer, feed.textureName, frames[from],
                            m_stepTargets[from].fbo);
            continue;
        }

        const bool warmUpTexture =
            feed.layer == model::PresetLayer::Texture && inputs.overrides == nullptr;

        if (warmUpTexture)
            continue; // a warm-up, as for the branches

        // The earlier preset's frame through its effects first, in a target after the branches'.
        const RenderTarget picture =
            RunSteps(frames[from], feed.steps, firstTarget + i, signals, buffers, true);
        FeedPresetInput(inputs, feed.layer, feed.textureName, picture.texture, picture.fbo);
    }
}

auto Lane::BranchIsDrawn(const VideoBranch& branch,
                         const VideoTextures& videos,
                         IsfNodeBuffers& buffers) const -> bool
{
    if (!StartsPicture(branch.steps))
        return FrameOf(videos, branch.source) != 0;

    const VideoStep& first = branch.steps.front();

    // An Image, a Text's letters, a Feedback's picture, or what a Blend reads, is transparent black
    // until it's ready.
    if (first.camera || first.image || first.blend || first.text || first.feedback)
        return true;

    if (first.field) // its shader, or its last good one
    {
        const std::string& node = first.field->node;
        return buffers.fields.contains(node) && buffers.fields.at(node).Ready();
    }

    const auto program = m_programs.find(first.isf->shader);
    return program != m_programs.end() && program->second->Ok();
}

void Lane::FeedPresetInput(PresetInputs& inputs,
                           model::PresetLayer layer,
                           const std::string& textureName,
                           GLuint texture,
                           GLuint fbo)
{
    switch (layer)
    {
        case model::PresetLayer::Feedback:
            inputs.feedback = texture;
            break;
        case model::PresetLayer::BeforeComposite:
            inputs.beforeComposite = texture;
            break;
        case model::PresetLayer::OnTop:
            inputs.onTop.push_back(texture);
            break;
        case model::PresetLayer::Texture:
            DrawIntoPresetTexture(inputs, textureName, fbo);
            break;
    }
}

void Lane::DrawIntoPresetTexture(PresetInputs& inputs, const std::string& name, GLuint fbo)
{
    if (inputs.overrides == nullptr)
        return;

    TextureOverride* target =
        FindOrCreateOverride(m_renderedLive, inputs.instance, name, *inputs.overrides);

    if (target == nullptr)
        return;

    // Image rows are stored top first, pictures bottom up: flip so the picture reads as the image
    // would.
    Blit(fbo, m_width, m_height, target->fbo, target->width, target->height, true);
}

void Lane::DrawPicture(Hosted& hosted,
                       const VideoTextures& videos,
                       bool warm,
                       const model::SignalValues& signals,
                       GLuint fbo)
{
    const std::vector<VideoBranch>& branches = hosted.plan.branches;

    if (branches.empty())
    {
        ClearToBlack(fbo);
        return;
    }

    RenderChainPresets(hosted, videos, warm, signals); // only ISF shaders' image inputs read them
    KeepPictures(hosted, signals);
    const VideoBranch& picture = branches.front();
    const GLuint video = FrameOf(videos, picture.source);
    DrawSteps(video, picture.steps, signals, hosted.buffers, fbo, false);
}

void Lane::DrawSteps(GLuint input,
                     const std::vector<VideoStep>& steps,
                     const model::SignalValues& signals,
                     IsfNodeBuffers& buffers,
                     GLuint fbo,
                     bool frame)
{
    const RenderTarget picture = BranchTarget(m_branchTargets, 0);
    const RenderTarget scratch = BranchTarget(m_branchScratch, 0);

    if (!HasModulations(steps))
    {
        m_chain->DrawPicture(input, steps, m_programs, buffers, m_isfClock, picture, scratch, fbo,
                             m_width, m_height, frame);
        return;
    }

    m_chain->DrawPicture(input, Modulated(steps, signals, &m_drawnSignals, m_missedSignals),
                         m_programs, buffers, m_isfClock, picture, scratch, fbo, m_width, m_height,
                         frame);
}

auto Lane::RunSteps(GLuint input,
                    const std::vector<VideoStep>& steps,
                    size_t index,
                    const model::SignalValues& signals,
                    IsfNodeBuffers& buffers,
                    bool frame) -> RenderTarget
{
    const RenderTarget picture = BranchTarget(m_branchTargets, index);
    const RenderTarget scratch =
        NeedsScratch(steps) ? BranchTarget(m_branchScratch, index) : RenderTarget{};

    if (!HasModulations(steps))
    {
        m_chain->RunSteps(input, steps, m_programs, buffers, m_isfClock, picture, scratch, m_width,
                          m_height, frame);
        return picture;
    }

    m_chain->RunSteps(input, Modulated(steps, signals, &m_drawnSignals, m_missedSignals),
                      m_programs, buffers, m_isfClock, picture, scratch, m_width, m_height, frame);
    return picture;
}

auto Lane::BranchTarget(std::vector<RenderTarget>& targets, size_t index) -> RenderTarget
{
    while (targets.size() <= index)
    {
        RenderTarget target;
        gl::GenTextures(1, &target.texture);
        gl::GenFramebuffers(1, &target.fbo);
        CreateTarget(target.texture, target.fbo, m_width, m_height);
        targets.push_back(target);
    }

    return targets[index];
}

void Lane::CreateTargets()
{
    gl::GenTextures(kSlots, m_slotTexture);
    gl::GenFramebuffers(kSlots, m_slotFbo);

    for (int i = 0; i < kSlots; ++i)
        CreateTarget(m_slotTexture[i], m_slotFbo[i], m_width, m_height);

    gl::GenTextures(1, &m_scratchTexture);
    gl::GenFramebuffers(1, &m_scratchFbo);
    CreateTarget(m_scratchTexture, m_scratchFbo, m_width, m_height);

    if (m_timerQuery[0] == 0)
        gl::GenQueries(kSlots, m_timerQuery);
}

void Lane::DestroyTargets()
{
    DestroySlotTargets();
    DestroyBranchTargets();
}

void Lane::DestroySlotTargets()
{
    if (m_slotFbo[0] == 0)
        return;

    gl::DeleteFramebuffers(kSlots, m_slotFbo);
    gl::DeleteTextures(kSlots, m_slotTexture);
    gl::DeleteFramebuffers(1, &m_scratchFbo);
    gl::DeleteTextures(1, &m_scratchTexture);

    std::fill(std::begin(m_slotFbo), std::end(m_slotFbo), 0u);
    std::fill(std::begin(m_slotTexture), std::end(m_slotTexture), 0u);
    m_scratchFbo = 0;
    m_scratchTexture = 0;
}

void Lane::DestroyBranchTargets()
{
    for (auto* targets : {&m_branchTargets, &m_branchScratch, &m_stepTargets})
    {
        for (auto& target : *targets)
        {
            gl::DeleteFramebuffers(1, &target.fbo);
            gl::DeleteTextures(1, &target.texture);
        }

        targets->clear();
    }
}

} // namespace gv::engine

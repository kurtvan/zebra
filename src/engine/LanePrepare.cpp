// Preparing a scene on a lane: loading its presets (the top one and those chained into it), warming
// them up, matching a chain to an edited plan, releasing them, and the lane's render size and
// frame rate.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

struct LoadFailure {
    bool failed{false};
    std::string message;
};

void OnPresetFailed(const char* /*filename*/, const char* message, void* userData)
{
    auto* failure = static_cast<LoadFailure*>(userData);
    failure->failed = true;
    failure->message = message != nullptr ? message : "unknown error";

    // projectM reports unreadable files as a bare "std::exception".
    if (failure->message == "std::exception")
        failure->message = "the preset file couldn't be read";
}

void SetTextureSearchPaths(projectm_handle instance, const std::vector<std::string>& texturePaths)
{
    if (texturePaths.empty())
        return;

    std::vector<const char*> paths;

    for (const auto& path : texturePaths)
        paths.push_back(path.c_str());

    projectm_set_texture_search_paths(instance, paths.data(), paths.size());
}

/// The warm-up drew into the buffers: the shaders start fresh when the scene goes live.
void ClearWarmUpDrawing(IsfNodeBuffers& buffers)
{
    for (auto& [node, nodeBuffers] : buffers)
        nodeBuffers.Clear();

    for (auto& [node, camera] : buffers.cameras)
        camera.Reset();

    for (auto& [node, picture] : buffers.fields)
        picture.Reset();

    for (auto& [node, particles] : buffers.particles)
        particles.Reset();

    for (auto& [node, kept] : buffers.kept)
        kept.Clear();
}

/// Draws the letters of `plan`'s Text nodes for a canvas `width` wide, also of those that wait for
/// a cut, so they're on the scene's, and the cut's, first frame.
void DrawLetters(const LanePlan& plan, IsfNodeBuffers& buffers, int width)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (step.text)
                buffers.texts[step.text->node].DrawLettersNow(step.text->look, width);
        }
    }

    for (const TextStep& text : plan.waitingTexts)
        buffers.texts[text.node].DrawLettersNow(text.look, width);
}

} // namespace

auto WaitingTexts(const model::Scene& scene, int item, const LanePlan& plan)
    -> std::vector<TextStep>
{
    const bool hasEntry = item >= 0 && item < static_cast<int>(scene.entries.size());

    if (!hasEntry)
        return {};

    std::vector<TextStep> waiting;

    for (const std::string& id : scene.entries[static_cast<size_t>(item)].nodes)
    {
        const model::Node* node = scene.graph.Find(id);
        const bool isText = node != nullptr && node->type == model::NodeType::Text;

        if (isText && !DrawsNode(plan, id))
            waiting.push_back({id, model::ParamsOf<model::TextParams>(*node)});
    }

    return waiting;
}

auto Lane::CreateInstance() -> projectm_handle
{
    projectm_handle instance = projectm_create();

    if (instance == nullptr)
        return nullptr;

    m_presetClock.Start(instance, ClockSeconds());

    projectm_set_fps(instance, m_presetFps);
    projectm_set_window_size(instance, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
    projectm_set_preset_locked(instance, true);
    projectm_set_hard_cut_enabled(instance, false);
    projectm_set_soft_cut_duration(instance, 0.0);
    projectm_set_preset_duration(instance, 1.0e9);
    SetTextureSearchPaths(instance, m_texturePaths);

    return instance;
}

void Lane::PrepareSceneInstance(const Job& job, bool keep)
{
    const bool releasedBeforeStart = keep && TakeReleased(job.instance);

    if (releasedBeforeStart)
        return;

    const auto start = Clock::now();
    LaneEvent event = StartPreparedEvent(job, keep);
    Hosted hosted{.plan = job.plan};

    LoadScenePresets(job, hosted, event);

    if (!event.error.empty())
    {
        DestroyHosted(hosted);
        event.prepareMs = MillisecondsSince(start);
        m_sink(std::move(event));
        return;
    }

    event.frameMs = WarmUpScene(job.plan, hosted);
    event.ok = true;
    event.prepareMs = MillisecondsSince(start);

    const bool releasedMeanwhile = keep && TakeReleased(job.instance);

    if (!keep || releasedMeanwhile)
    {
        DestroyHosted(hosted);
        DropUnusedPrograms();

        if (!keep)
            m_sink(std::move(event));

        return;
    }

    m_instances[job.instance] = std::move(hosted);
    m_sink(std::move(event));
}

auto Lane::TakeReleased(InstanceId instance) -> bool
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_released.erase(instance) > 0;
}

auto Lane::StartPreparedEvent(const Job& job, bool keep) const -> LaneEvent
{
    LaneEvent event;
    event.type = keep ? LaneEvent::Type::Prepared : LaneEvent::Type::Warmed;
    event.lane = m_id;
    event.instance = job.instance;
    event.scene = job.scene;
    event.presetPath = job.presetPath;
    event.node = job.plan.presetNode;
    return event;
}

void Lane::LoadScenePresets(const Job& job, Hosted& hosted, LaneEvent& event)
{
    // A picture with no preset has no projectM instance of its own: only its shaders are compiled
    // and warmed up. A preset has one, and so does each preset chained into either: the scene is
    // ready when all of them are.
    if (!job.plan.picture)
    {
        hosted.handle = LoadPreset(job.presetPath, event.error);
        hosted.path = job.presetPath;
    }

    for (size_t i = 0; i < job.plan.chain.size() && event.error.empty(); ++i)
    {
        const LaneStep& step = job.plan.chain[i];
        hosted.chain.push_back({LoadPreset(step.presetPath, event.error), step.presetPath, {}});

        const bool chainedPresetFailed = !event.error.empty();

        if (chainedPresetFailed)
        {
            event.presetPath = step.presetPath; // the error is that preset's
            event.node = step.presetNode;
        }
    }
}

auto Lane::WarmUpScene(const LanePlan& plan, Hosted& hosted) -> double
{
    CompileShaders(plan); // effects on a preset's frame may have shaders with no video
    CompileFieldShaders(plan, hosted.buffers);
    CompileCameraShaders(plan, hosted.buffers);
    CompilePicturePushShaders(plan, hosted.buffers);
    DrawLetters(plan, hosted.buffers, m_width);

    // Warm up with a placeholder for each video so the chain and blend shaders are compiled now,
    // not on the first live frame.
    VideoTextures videos;

    for (const std::string& node : plan.videoNodes)
        videos[node] = PlaceholderVideo();

    // Two warm-up draws absorb the driver's deferred first-draw compile (M1 results); the second
    // is close to the steady frame time and flags heavy presets.
    DrawWarmUpFrame(plan, hosted, videos);
    const auto second = Clock::now();
    DrawWarmUpFrame(plan, hosted, videos);
    const double frameMs = MillisecondsSince(second);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    DetachLayerTextures(plan, hosted);
    ClearWarmUpDrawing(hosted.buffers);

    return frameMs;
}

void Lane::DrawWarmUpFrame(const LanePlan& plan, Hosted& hosted, const VideoTextures& videos)
{
    if (plan.picture)
        DrawPicture(hosted, videos, true, {}, m_scratchFbo);
    else
        RenderPresets(hosted, videos, true, {}, {m_scratchTexture, m_scratchFbo});

    EndFrameOfKept(hosted.buffers);
    glFinish();
}

auto Lane::PlaceholderVideo() -> GLuint
{
    if (m_placeholderVideo != 0)
        return m_placeholderVideo;

    const unsigned char black[4] = {0, 0, 0, 255};

    gl::GenTextures(1, &m_placeholderVideo);
    glBindTexture(GL_TEXTURE_2D, m_placeholderVideo);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);

    // Without mipmaps the default minification filter leaves the texture incomplete.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glBindTexture(GL_TEXTURE_2D, 0);

    return m_placeholderVideo;
}

void Lane::DetachLayerTextures(const LanePlan& plan, const Hosted& hosted)
{
    std::vector<projectm_handle> handles;

    if (!plan.picture)
        handles.push_back(hosted.handle);

    for (const auto& preset : hosted.chain)
        handles.push_back(preset.handle);

    for (projectm_handle handle : handles)
    {
        projectm_set_layer_texture(handle, PROJECTM_LAYER_FEEDBACK, 0);
        projectm_set_layer_texture(handle, PROJECTM_LAYER_BEFORE_COMPOSITE, 0);
    }
}

auto Lane::LoadPreset(const std::string& path, std::string& error) -> projectm_handle
{
    projectm_handle instance = CreateInstance();

    if (instance == nullptr)
    {
        error = "projectm_create failed";
        return nullptr;
    }

    LoadFailure failure;
    projectm_set_preset_switch_failed_event_callback(instance, &OnPresetFailed, &failure);
    projectm_load_preset_file(instance, path.c_str(), false);
    projectm_set_preset_switch_failed_event_callback(instance, nullptr, nullptr);

    if (!failure.failed)
        return instance;

    DestroyInstance(instance);
    error = failure.message;
    GV_LOG_WARN(kLogCategory, "lane %d: preset failed to load: %s: %s", m_id, path.c_str(),
                failure.message.c_str());
    return nullptr;
}

void Lane::Rechain(InstanceId id, Hosted& hosted, const LanePlan& plan)
{
    std::vector<ChainPreset> chain;

    for (const LaneStep& step : plan.chain)
        chain.push_back(TakeOrLoadChainPreset(id, hosted.chain, step));

    for (auto& gone : hosted.chain)
        DestroyChainPreset(gone);

    hosted.chain = std::move(chain);
}

auto Lane::TakeOrLoadChainPreset(InstanceId id,
                                 std::vector<ChainPreset>& chain,
                                 const LaneStep& step) -> ChainPreset
{
    const auto kept = std::find_if(chain.begin(), chain.end(), [&](const ChainPreset& preset) {
        return preset.handle != nullptr && preset.path == step.presetPath;
    });

    if (kept != chain.end())
    {
        ChainPreset preset = std::move(*kept);
        *kept = {};
        RestoreTextures(id, step.branches, step.feeds, preset.textures);
        return preset;
    }

    GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: loading chained preset %s", m_id,
                static_cast<unsigned long long>(id), step.presetPath.c_str());

    std::string error;
    return {LoadPreset(step.presetPath, error), step.presetPath, {}};
}

void Lane::ReleaseInstance(InstanceId instance)
{
    DestroyHostedInstance(instance);
    TakeReleased(instance); // released now: no longer waiting to be
}

void Lane::DestroyHostedInstance(InstanceId instance)
{
    const auto hosted = m_instances.find(instance);

    if (hosted == m_instances.end())
        return;

    DestroyHosted(hosted->second);
    m_instances.erase(hosted);
    DropUnusedPrograms();
}

void Lane::DestroyHosted(Hosted& hosted)
{
    DeleteOverrides(hosted.textures);
    DestroyInstance(hosted.handle);

    for (auto& preset : hosted.chain)
        DestroyChainPreset(preset);

    hosted = {};
}

void Lane::DestroyChainPreset(ChainPreset& preset)
{
    DeleteOverrides(preset.textures);
    DestroyInstance(preset.handle);
}

void Lane::DestroyInstance(projectm_handle instance)
{
    if (instance == nullptr)
        return; // a picture with no preset has none

    m_presetClock.Forget(instance);
    projectm_destroy(instance);
}

void Lane::ApplySettings(const Job& job)
{
    m_texturePaths = job.texturePaths;
    SetPresetFps(job.presetFps);
    m_chain->WaitForLetters(job.waitForLetters);

    const bool targetsFitSize = job.width == m_width && job.height == m_height && m_slotFbo[0] != 0;

    if (targetsFitSize)
        return;

    m_width = job.width;
    m_height = job.height;
    DestroyTargets(); // branch targets too: they're recreated at the new size on first use
    CreateTargets();

    const auto width = static_cast<size_t>(m_width);
    const auto height = static_cast<size_t>(m_height);
    ForEachPreset([&](projectm_handle preset) { projectm_set_window_size(preset, width, height); });

    glFinish();
}

void Lane::SetPresetFps(int fps)
{
    if (fps == m_presetFps)
        return;

    m_presetFps = fps;
    ForEachPreset([&](projectm_handle preset) { projectm_set_fps(preset, fps); });
}

void Lane::ForEachPreset(const std::function<void(projectm_handle)>& apply)
{
    for (auto& [id, hosted] : m_instances)
    {
        if (hosted.handle != nullptr)
            apply(hosted.handle);

        for (const auto& preset : hosted.chain)
        {
            if (preset.handle != nullptr)
                apply(preset.handle);
        }
    }
}

} // namespace gv::engine

#include "engine/Lane.hpp"

#include "common/log.hpp"

#include <algorithm>
#include <chrono>

namespace gv::engine {

namespace {

constexpr const char* kLogCategory = "lane";

using Clock = std::chrono::steady_clock;

auto MillisecondsSince(Clock::time_point start) -> double
{
    return std::chrono::duration<double, std::milli>(Clock::now() - start).count();
}

struct LoadFailure
{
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

void AddPcm(projectm_handle instance, const std::vector<float>& samples)
{
    const size_t maxFrames = projectm_pcm_get_max_samples();
    const size_t frames = samples.size() / 2;
    for (size_t offset = 0; offset < frames; offset += maxFrames)
    {
        const size_t count = std::min(maxFrames, frames - offset);
        projectm_pcm_add_float(instance, samples.data() + offset * 2, static_cast<unsigned int>(count), PROJECTM_STEREO);
    }
}

/// The steps of every picture `plan` draws: the video branches of its top preset (or picture) and of the presets
/// chained into it, the effects on chained presets' frames, and those on the way to the viewport.
auto AllSteps(const LanePlan& plan) -> std::vector<const std::vector<VideoStep>*>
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

auto DrawsVideo(const LanePlan& plan) -> bool
{
    return !plan.branches.empty() || std::any_of(plan.chain.begin(), plan.chain.end(), [](const LaneStep& step) { return !step.branches.empty(); });
}

auto DrawsTexture(const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds, const std::string& name) -> bool
{
    return std::any_of(branches.begin(), branches.end(), [&](const VideoBranch& branch) {
               return branch.layer == model::PresetLayer::Texture && branch.textureName == name;
           }) ||
           std::any_of(feeds.begin(), feeds.end(), [&](const StepFeed& feed) { return feed.layer == model::PresetLayer::Texture && feed.textureName == name; });
}

/// True if one of `steps` draws an ISF shader for which `match` is true.
template <typename Match>
auto DrawsIsf(const std::vector<VideoStep>& steps, Match match) -> bool
{
    return std::any_of(steps.begin(), steps.end(), [&](const VideoStep& step) { return step.isf && match(*step.isf); });
}

/// True if `plan` draws ISF, Camera or Draw field node `node`.
auto DrawsNode(const LanePlan& plan, const std::string& node) -> bool
{
    const auto all = AllSteps(plan);
    return std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
        return DrawsIsf(*steps, [&](const IsfStep& isf) { return isf.node == node; }) ||
               std::any_of(steps->begin(), steps->end(), [&](const VideoStep& step) { return (step.camera && step.camera->node == node) || (step.field && step.field->node == node); });
    });
}

auto AttachedFbo(GLuint texture) -> GLuint
{
    GLuint fbo = 0;
    glGenFramebuffers(1, &fbo);
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, texture, 0);
    const bool complete = glCheckFramebufferStatus(GL_FRAMEBUFFER) == GL_FRAMEBUFFER_COMPLETE;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!complete)
    {
        glDeleteFramebuffers(1, &fbo);
        return 0;
    }
    return fbo;
}

/// Copies all of `from` into all of `to` (1:1 when the sizes match).
void Blit(GLuint from, int fromWidth, int fromHeight, GLuint to, int toWidth, int toHeight, bool flip)
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, from);
    glBindFramebuffer(GL_DRAW_FRAMEBUFFER, to);
    glBlitFramebuffer(0, 0, fromWidth, fromHeight, 0, flip ? toHeight : 0, toWidth, flip ? 0 : toHeight, GL_COLOR_BUFFER_BIT,
                      fromWidth == toWidth && fromHeight == toHeight ? GL_NEAREST : GL_LINEAR);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

} // namespace

Lane::Lane(int id, SDL_Window* window, SDL_GLContext context, EventSink sink)
    : m_id(id)
    , m_window(window)
    , m_context(context)
    , m_sink(std::move(sink))
{
    m_thread = std::thread([this] { Run(); });
}

Lane::~Lane()
{
    Job shutdown;
    shutdown.type = Job::Type::Shutdown;
    Push(std::move(shutdown), false);
    m_thread.join();
    SDL_GL_DeleteContext(m_context);
    SDL_DestroyWindow(m_window);
}

void Lane::Configure(int width, int height, std::vector<std::string> texturePaths, int presetFps)
{
    Job job;
    job.type = Job::Type::Configure;
    job.width = width;
    job.height = height;
    job.texturePaths = std::move(texturePaths);
    job.presetFps = presetFps;
    Push(std::move(job), true);
}

void Lane::Prepare(InstanceId instance, int scene, std::string presetPath, LanePlan plan, bool priority)
{
    Job job;
    job.type = Job::Type::Prepare;
    job.instance = instance;
    job.scene = scene;
    job.presetPath = std::move(presetPath);
    job.plan = std::move(plan);
    Push(std::move(job), priority);
}

void Lane::Warm(int scene, std::string presetPath)
{
    Job job;
    job.type = Job::Type::Warm;
    job.scene = scene;
    job.presetPath = std::move(presetPath);
    Push(std::move(job), false);
}

void Lane::Release(InstanceId instance)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // A queued prepare is simply dropped; one in progress is destroyed when it finishes.
        auto queued = std::find_if(m_jobs.begin(), m_jobs.end(), [&](const Job& job) {
            return job.type == Job::Type::Prepare && job.instance == instance;
        });
        if (queued != m_jobs.end())
        {
            m_jobs.erase(queued);
            return;
        }
        m_released.insert(instance);
        if (m_live == instance)
        {
            m_live = 0;
        }
    }
    Job job;
    job.type = Job::Type::Release;
    job.instance = instance;
    Push(std::move(job), true);
}

void Lane::SetPlan(InstanceId instance, LanePlan plan)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        // Not prepared yet: it's prepared with the new plan.
        auto queued = std::find_if(m_jobs.begin(), m_jobs.end(), [&](const Job& job) {
            return job.type == Job::Type::Prepare && job.instance == instance;
        });
        if (queued != m_jobs.end())
        {
            queued->plan = std::move(plan);
            return;
        }
    }
    Job job;
    job.type = Job::Type::SetPlan;
    job.instance = instance;
    job.plan = std::move(plan);
    Push(std::move(job), true);
}

void Lane::ResetShader(InstanceId instance, std::string node)
{
    Job job;
    job.type = Job::Type::ResetShader;
    job.instance = instance;
    job.node = std::move(node);
    Push(std::move(job), true);
}

auto Lane::CancelQueued() -> std::pair<std::vector<InstanceId>, std::vector<std::pair<int, std::string>>>
{
    std::pair<std::vector<InstanceId>, std::vector<std::pair<int, std::string>>> cancelled;
    std::lock_guard<std::mutex> lock(m_mutex);
    for (auto it = m_jobs.begin(); it != m_jobs.end();)
    {
        if (it->type == Job::Type::Prepare)
        {
            cancelled.first.push_back(it->instance);
            it = m_jobs.erase(it);
        }
        else if (it->type == Job::Type::Warm)
        {
            cancelled.second.emplace_back(it->scene, it->presetPath);
            it = m_jobs.erase(it);
        }
        else
        {
            ++it;
        }
    }
    return cancelled;
}

void Lane::SetLive(InstanceId instance)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_live = instance;
}

void Lane::Tick(HeardAudio audio, long long tick, VideoFrame video, model::SignalValues signals, double seconds)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_pendingTick.has = true;
        for (auto& [key, chunk] : audio)
        {
            if (chunk && !chunk->empty())
                m_pendingTick.audio[key].push_back(std::move(chunk));
        }
        m_pendingTick.tick = tick;
        m_pendingTick.video = video;
        m_pendingTick.signals = std::move(signals);
        m_pendingTick.seconds = seconds;
    }
    m_cv.notify_one();
}

auto Lane::TakeLatest() -> PublishedFrame
{
    std::lock_guard<std::mutex> lock(m_publishMutex);
    if (m_publishedTaken)
    {
        return {};
    }
    m_publishedTaken = true;
    return m_published;
}

auto Lane::QueuedJobs() const -> size_t
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_jobs.size();
}

auto Lane::LiveRenderMs() const -> double
{
    std::lock_guard<std::mutex> lock(m_publishMutex);
    return m_liveRenderMs;
}

auto Lane::LiveGpuMs() const -> double
{
    std::lock_guard<std::mutex> lock(m_publishMutex);
    return m_liveGpuMs;
}

auto Lane::IsQuick(const Job& job) -> bool
{
    switch (job.type)
    {
        case Job::Type::Release:
        case Job::Type::Configure:
        case Job::Type::SetPlan:
        case Job::Type::ResetShader:
            return true;
        case Job::Type::Prepare:
        case Job::Type::Warm:
        case Job::Type::Shutdown:
            return false;
    }
    return false;
}

void Lane::Push(Job job, bool front)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (job.type == Job::Type::SetPlan)
        {
            // A newer plan for the same instance replaces one not applied yet.
            std::erase_if(m_jobs, [&](const Job& queued) { return queued.type == Job::Type::SetPlan && queued.instance == job.instance; });
        }
        if (front)
        {
            // Quick jobs stay at the front in the order they came, ahead of everything else.
            const auto after = std::find_if(m_jobs.begin(), m_jobs.end(), [](const Job& queued) { return !IsQuick(queued); });
            m_jobs.insert(after, std::move(job));
        }
        else
        {
            m_jobs.push_back(std::move(job));
        }
    }
    m_cv.notify_one();
}

void Lane::Run()
{
    if (SDL_GL_MakeCurrent(m_window, m_context) != 0)
    {
        GV_LOG_ERROR(kLogCategory, "lane %d: could not make its GL context current: %s", m_id, SDL_GetError());
    }
    m_chain = std::make_unique<VideoChain>();

    while (true)
    {
        PendingTick tick;
        Job job;
        bool haveJob = false;
        {
            std::unique_lock<std::mutex> lock(m_mutex);
            m_cv.wait(lock, [this] { return m_pendingTick.has || !m_jobs.empty(); });
            // Ticks first: the live scene must never wait behind preparation work. Quick jobs (edits, releases)
            // still go before a pending tick: a frame slower than the tick interval always leaves one pending.
            if (m_pendingTick.has && (m_jobs.empty() || !IsQuick(m_jobs.front())))
            {
                tick = std::move(m_pendingTick);
                m_pendingTick = {};
            }
            else
            {
                job = std::move(m_jobs.front());
                m_jobs.pop_front();
                haveJob = true;
            }
        }

        if (!haveJob)
        {
            DoTick(std::move(tick));
            continue;
        }

        switch (job.type)
        {
            case Job::Type::Prepare:
                DoPrepare(job, true);
                break;
            case Job::Type::Warm:
                DoPrepare(job, false);
                break;
            case Job::Type::Release:
                DoRelease(job.instance);
                break;
            case Job::Type::Configure:
                DoConfigure(job);
                break;
            case Job::Type::SetPlan:
                if (auto hosted = m_instances.find(job.instance); hosted != m_instances.end())
                {
                    CompileShaders(job.plan);
                    CompileFieldShaders(job.plan, hosted->second.buffers);
                    Rechain(job.instance, hosted->second, job.plan);
                    hosted->second.plan = job.plan;
                    RestoreTextures(job.instance, job.plan.branches, job.plan.feeds, hosted->second.textures);
                    std::erase_if(hosted->second.buffers, [&](const auto& entry) { return !DrawsNode(job.plan, entry.first); });
                    std::erase_if(hosted->second.buffers.cameras, [&](const auto& entry) { return !DrawsNode(job.plan, entry.first); });
                    std::erase_if(hosted->second.buffers.fields, [&](const auto& entry) { return !DrawsNode(job.plan, entry.first); });
                    DropUnusedPrograms();
                }
                break;
            case Job::Type::ResetShader:
                if (auto hosted = m_instances.find(job.instance); hosted != m_instances.end())
                {
                    if (auto buffers = hosted->second.buffers.find(job.node); buffers != hosted->second.buffers.end())
                        buffers->second.Clear();
                }
                break;
            case Job::Type::Shutdown:
                for (auto& [id, hosted] : m_instances)
                    DestroyHosted(hosted);
                m_instances.clear();
                m_programs.clear();
                m_fieldShaders.clear();
                if (m_placeholderVideo != 0)
                    glDeleteTextures(1, &m_placeholderVideo);
                m_chain.reset();
                {
                    std::lock_guard<std::mutex> lock(m_publishMutex);
                    if (m_published.fence != nullptr && !m_publishedTaken)
                        glDeleteSync(m_published.fence);
                    m_published = {};
                }
                DestroyTargets();
                if (m_timerQuery[0] != 0)
                    glDeleteQueries(kSlots, m_timerQuery);
                glFinish();
                SDL_GL_MakeCurrent(m_window, nullptr);
                return;
        }
    }
}

auto Lane::CreateInstance() -> projectm_handle
{
    projectm_handle instance = projectm_create();
    if (instance == nullptr)
    {
        return nullptr;
    }
    m_presetClock.Start(instance, ClockSeconds());
    projectm_set_fps(instance, m_presetFps);
    projectm_set_window_size(instance, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
    projectm_set_preset_locked(instance, true);
    projectm_set_hard_cut_enabled(instance, false);
    projectm_set_soft_cut_duration(instance, 0.0);
    projectm_set_preset_duration(instance, 1.0e9);
    if (!m_texturePaths.empty())
    {
        std::vector<const char*> paths;
        for (const auto& path : m_texturePaths)
            paths.push_back(path.c_str());
        projectm_set_texture_search_paths(instance, paths.data(), paths.size());
    }
    return instance;
}

void Lane::DoPrepare(const Job& job, bool keep)
{
    if (keep)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        if (m_released.erase(job.instance) > 0)
        {
            return;
        }
    }

    const auto start = Clock::now();
    LaneEvent event;
    event.type = keep ? LaneEvent::Type::Prepared : LaneEvent::Type::Warmed;
    event.lane = m_id;
    event.instance = job.instance;
    event.scene = job.scene;
    event.presetPath = job.presetPath;
    event.node = job.plan.presetNode;

    // A picture with no preset has no projectM instance: only its shaders are compiled and warmed up. A preset
    // has one, and so does each preset chained into it: the scene is ready when all of them are.
    const bool picture = job.plan.picture;
    Hosted hosted{nullptr, job.plan, {}, {}, {}};
    if (!picture)
    {
        hosted.handle = LoadPreset(job.presetPath, event.error);
        for (size_t i = 0; i < job.plan.chain.size() && event.error.empty(); ++i)
        {
            hosted.chain.push_back({LoadPreset(job.plan.chain[i].presetPath, event.error), job.plan.chain[i].presetPath, {}});
            if (!event.error.empty())
            {
                event.presetPath = job.plan.chain[i].presetPath; // the error is that preset's
                event.node = job.plan.chain[i].presetNode;
            }
        }
    }
    if (!event.error.empty())
    {
        DestroyHosted(hosted);
        event.prepareMs = MillisecondsSince(start);
        m_sink(std::move(event));
        return;
    }

    // Warm up with a placeholder video so the chain and blend shaders are compiled now, not on the first
    // live frame.
    GLuint video = 0;
    CompileShaders(job.plan); // effects on a preset's frame may have shaders with no video
    CompileFieldShaders(job.plan, hosted.buffers);
    if (DrawsVideo(job.plan))
    {
        if (m_placeholderVideo == 0)
        {
            const unsigned char black[4] = {0, 0, 0, 255};
            glGenTextures(1, &m_placeholderVideo);
            glBindTexture(GL_TEXTURE_2D, m_placeholderVideo);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, 1, 1, 0, GL_RGBA, GL_UNSIGNED_BYTE, black);
            // Without mipmaps the default minification filter leaves the texture incomplete.
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glBindTexture(GL_TEXTURE_2D, 0);
        }
        video = m_placeholderVideo;
    }

    // Two warm-up draws absorb the driver's deferred first-draw compile (M1 results); the second is
    // close to the steady frame time and flags heavy presets.
    auto warmFrame = [&] {
        if (picture)
            DrawPicture(job.plan, video, {}, hosted.buffers, m_scratchFbo);
        else
            RenderPresets(hosted, video, true, {}, m_scratchFbo);
        glFinish();
    };
    warmFrame();
    const auto second = Clock::now();
    warmFrame();
    event.frameMs = MillisecondsSince(second);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (!picture)
    {
        std::vector<projectm_handle> handles{hosted.handle};
        for (const auto& preset : hosted.chain)
            handles.push_back(preset.handle);
        for (projectm_handle handle : handles)
        {
            projectm_set_layer_texture(handle, PROJECTM_LAYER_FEEDBACK, 0);
            projectm_set_layer_texture(handle, PROJECTM_LAYER_BEFORE_COMPOSITE, 0);
        }
    }

    // The warm-up drew into the buffers: the shaders start fresh when the scene goes live.
    for (auto& [node, nodeBuffers] : hosted.buffers)
        nodeBuffers.Clear();
    for (auto& [node, camera] : hosted.buffers.cameras)
        camera.Reset();
    for (auto& [node, picture] : hosted.buffers.fields)
        picture.Reset();

    event.ok = true;
    event.prepareMs = MillisecondsSince(start);

    bool releasedMeanwhile = false;
    if (keep)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        releasedMeanwhile = m_released.erase(job.instance) > 0;
    }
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
    GV_LOG_WARN(kLogCategory, "lane %d: preset failed to load: %s: %s", m_id, path.c_str(), failure.message.c_str());
    return nullptr;
}

void Lane::DestroyHosted(Hosted& hosted)
{
    for (auto& [name, override] : hosted.textures)
        DeleteOverride(override);
    DestroyInstance(hosted.handle);
    for (auto& preset : hosted.chain)
    {
        for (auto& [name, override] : preset.textures)
            DeleteOverride(override);
        DestroyInstance(preset.handle);
    }
    hosted = {};
}

void Lane::DestroyInstance(projectm_handle instance)
{
    if (instance == nullptr)
        return; // a picture with no preset has none
    m_presetClock.Forget(instance);
    projectm_destroy(instance);
}

auto Lane::ClockSeconds() const -> double
{
    // The engine clock (live or stepped), as of the newest tick. Warm-up frames between ticks reuse it.
    return m_tickSeconds;
}

void Lane::Rechain(InstanceId id, Hosted& hosted, const LanePlan& plan)
{
    std::vector<ChainPreset> chain;
    for (const LaneStep& step : plan.chain)
    {
        auto kept = std::find_if(hosted.chain.begin(), hosted.chain.end(),
                                 [&](const ChainPreset& preset) { return preset.handle != nullptr && preset.path == step.presetPath; });
        if (kept != hosted.chain.end())
        {
            chain.push_back(std::move(*kept));
            *kept = {};
            RestoreTextures(id, step.branches, step.feeds, chain.back().textures);
            continue;
        }
        GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: loading chained preset %s", m_id, static_cast<unsigned long long>(id),
                    step.presetPath.c_str());
        std::string error;
        chain.push_back({LoadPreset(step.presetPath, error), step.presetPath, {}});
    }
    for (auto& gone : hosted.chain)
    {
        for (auto& [name, override] : gone.textures)
            DeleteOverride(override);
        DestroyInstance(gone.handle);
    }
    hosted.chain = std::move(chain);
}

void Lane::DoRelease(InstanceId id)
{
    auto it = m_instances.find(id);
    if (it != m_instances.end())
    {
        DestroyHosted(it->second);
        m_instances.erase(it);
        DropUnusedPrograms();
    }
    std::lock_guard<std::mutex> lock(m_mutex);
    m_released.erase(id);
}

void Lane::SetPresetFps(int fps)
{
    if (fps == m_presetFps)
        return;
    m_presetFps = fps;
    for (auto& [id, hosted] : m_instances)
    {
        if (hosted.handle != nullptr)
            projectm_set_fps(hosted.handle, fps);
        for (const auto& preset : hosted.chain)
        {
            if (preset.handle != nullptr)
                projectm_set_fps(preset.handle, fps);
        }
    }
}

void Lane::DoConfigure(const Job& job)
{
    m_texturePaths = job.texturePaths;
    SetPresetFps(job.presetFps);
    if (job.width == m_width && job.height == m_height && m_slotFbo[0] != 0)
    {
        return;
    }
    m_width = job.width;
    m_height = job.height;
    DestroyTargets(); // branch targets too: they're recreated at the new size on first use
    CreateTargets();
    for (auto& [id, hosted] : m_instances)
    {
        if (hosted.handle != nullptr)
            projectm_set_window_size(hosted.handle, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
        for (const auto& preset : hosted.chain)
        {
            if (preset.handle != nullptr)
                projectm_set_window_size(preset.handle, static_cast<size_t>(m_width), static_cast<size_t>(m_height));
        }
    }
    glFinish();
}

void Lane::DoTick(PendingTick tick)
{
    m_tickSeconds = tick.seconds;
    InstanceId live = 0;
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        live = m_live;
    }
    // Each preset (the top one and those chained into it) hears what's wired into it.
    auto hear = [&](projectm_handle handle, const std::string& key) {
        const auto heard = tick.audio.find(key);
        if (handle == nullptr || heard == tick.audio.end())
            return; // no preset, or no audio this tick
        for (const auto& chunk : heard->second)
            AddPcm(handle, *chunk);
    };
    for (auto& [id, hosted] : m_instances)
    {
        hear(hosted.handle, hosted.plan.audio);
        for (size_t i = 0; i < hosted.chain.size() && i < hosted.plan.chain.size(); ++i)
            hear(hosted.chain[i].handle, hosted.plan.chain[i].audio);
    }

    auto it = m_instances.find(live);
    if (live != m_renderedLive)
    {
        // A different instance went live (or none): an untaken frame belongs to the old one.
        std::lock_guard<std::mutex> lock(m_publishMutex);
        if (m_published.fence != nullptr && !m_publishedTaken)
            glDeleteSync(m_published.fence);
        m_published = {};
        m_publishedTaken = true;
        m_renderedLive = live;
        // Fresh on entry: its shaders' TIME starts at 0 (their buffers were cleared when it was prepared).
        m_shaderTime.Restart(tick.seconds);
        m_isfClock.time = 0.f;
    }
    if (it == m_instances.end())
    {
        return;
    }
    if (const int delay = m_tickDelayMs.load(); delay > 0)
        std::this_thread::sleep_for(std::chrono::milliseconds(delay));

    const auto start = Clock::now();
    m_shaderTime.Advance(tick.seconds);
    m_isfClock.timeDelta = static_cast<float>(m_shaderTime.Delta());
    m_isfClock.time = static_cast<float>(m_shaderTime.Time());
    m_isfClock.frame = m_isfClock.frameIndex; // an ISF node feeding several places draws once (IsfBuffers::Render)
    const int slot = static_cast<int>(tick.tick % kSlots);

    // GPU time of earlier frames, read without waiting once the result is available.
    for (int i = 0; i < kSlots; ++i)
    {
        if (!m_queryPending[i])
            continue;
        GLint available = 0;
        glGetQueryObjectiv(m_timerQuery[i], GL_QUERY_RESULT_AVAILABLE, &available);
        if (available)
        {
            GLuint64 nanoseconds = 0;
            glGetQueryObjectui64v(m_timerQuery[i], GL_QUERY_RESULT, &nanoseconds);
            m_queryPending[i] = false;
            std::lock_guard<std::mutex> lock(m_publishMutex);
            m_liveGpuMs = m_liveGpuMs * 0.9 + (static_cast<double>(nanoseconds) / 1.0e6) * 0.1;
        }
    }
    const bool timeThisFrame = !m_queryPending[slot];
    // Video: wait (on the GPU) until the producer finished writing this frame, then draw it through the plan.
    const LanePlan& plan = it->second.plan;
    const GLuint video = DrawsVideo(plan) ? tick.video.texture : 0;
    if (video != 0 && tick.video.fence != nullptr && glIsSync(tick.video.fence))
    {
        glWaitSync(tick.video.fence, 0, GL_TIMEOUT_IGNORED);
    }

    if (timeThisFrame)
        glBeginQuery(GL_TIME_ELAPSED, m_timerQuery[slot]);

    if (it->second.handle == nullptr) // prepared with no preset (an edit may have left it nothing to show)
    {
        DrawPicture(plan, video, tick.signals, it->second.buffers, m_slotFbo[slot]);
        m_isfClock.frameIndex++;
        m_drawnSignals = tick.signals;
    }
    else
    {
        RenderPresets(it->second, video, false, tick.signals, m_slotFbo[slot]);
        m_isfClock.frameIndex++;
        m_drawnSignals = tick.signals;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);

    if (timeThisFrame)
    {
        glEndQuery(GL_TIME_ELAPSED);
        m_queryPending[slot] = true;
    }
    GLsync fence = glFenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();
    const double ms = MillisecondsSince(start);

    std::lock_guard<std::mutex> lock(m_publishMutex);
    if (m_published.fence != nullptr && !m_publishedTaken)
        glDeleteSync(m_published.fence);
    m_published = {m_slotTexture[slot], fence, tick.tick, live};
    m_publishedTaken = false;
    m_liveRenderMs = m_liveRenderMs * 0.9 + ms * 0.1;
}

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

void Lane::DeleteOverride(TextureOverride& override)
{
    if (override.fbo != 0)
        glDeleteFramebuffers(1, &override.fbo);
    if (override.backupFbo != 0)
        glDeleteFramebuffers(1, &override.backupFbo);
    if (override.backup != 0)
        glDeleteTextures(1, &override.backup);
    override = {};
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

auto Lane::Override(InstanceId id, projectm_handle instance, const std::string& name, TextureOverrides& overrides) -> TextureOverride*
{
    if (auto it = overrides.find(name); it != overrides.end())
        return it->second.texture != 0 ? &it->second : nullptr;

    TextureOverride& override = overrides[name];
    uint32_t texture = 0;
    if (!projectm_get_preset_texture(instance, name.c_str(), &texture, &override.width, &override.height) || override.width <= 0 ||
        override.height <= 0)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: instance %llu: the preset has no texture \"%s\" to put video into", m_id,
                    static_cast<unsigned long long>(id), name.c_str());
        override = {};
        return nullptr;
    }
    override.texture = texture;
    override.fbo = AttachedFbo(texture);
    glGenTextures(1, &override.backup);
    glBindTexture(GL_TEXTURE_2D, override.backup);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA8, override.width, override.height, 0, GL_RGBA, GL_UNSIGNED_BYTE, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glBindTexture(GL_TEXTURE_2D, 0);
    override.backupFbo = AttachedFbo(override.backup);
    if (override.fbo == 0 || override.backupFbo == 0)
    {
        GV_LOG_WARN(kLogCategory, "lane %d: instance %llu: texture \"%s\" can't be drawn into", m_id, static_cast<unsigned long long>(id),
                    name.c_str());
        DeleteOverride(override);
        return nullptr;
    }
    Blit(override.fbo, override.width, override.height, override.backupFbo, override.width, override.height, false);
    GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: video replaces texture \"%s\" (%dx%d)", m_id, static_cast<unsigned long long>(id),
                name.c_str(), override.width, override.height);
    return &override;
}

void Lane::RestoreTextures(InstanceId id, const std::vector<VideoBranch>& branches, const std::vector<StepFeed>& feeds,
                           TextureOverrides& overrides)
{
    for (auto it = overrides.begin(); it != overrides.end();)
    {
        if (DrawsTexture(branches, feeds, it->first))
        {
            ++it;
            continue;
        }
        TextureOverride& override = it->second;
        if (override.texture != 0)
        {
            Blit(override.backupFbo, override.width, override.height, override.fbo, override.width, override.height, false);
            GV_LOG_INFO(kLogCategory, "lane %d: instance %llu: texture \"%s\" is the preset's image again", m_id,
                        static_cast<unsigned long long>(id), it->first.c_str());
        }
        DeleteOverride(override);
        it = overrides.erase(it);
    }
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

void Lane::CompileShaders(const LanePlan& plan)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.isf || m_programs.contains(step.isf->shader))
                continue;
            const auto start = Clock::now();
            LaneEvent event;
            event.type = LaneEvent::Type::ShaderCompiled;
            event.lane = m_id;
            event.shaderPath = step.isf->path.string();
            event.error = CompileIsf(m_programs, step.isf->shader, LastGoodShader(step.isf->path));
            event.ok = event.error.empty();
            event.prepareMs = MillisecondsSince(start);
            if (!event.ok)
                GV_LOG_WARN(kLogCategory, "lane %d: ISF shader didn't compile: %s: %s", m_id, event.shaderPath.c_str(), event.error.c_str());
            m_sink(std::move(event));
        }
    }
}

void Lane::CompileFieldShaders(const LanePlan& plan, IsfNodeBuffers& buffers)
{
    for (const std::vector<VideoStep>* steps : AllSteps(plan))
    {
        for (const auto& step : *steps)
        {
            if (!step.field)
                continue;
            auto shader = FieldShaderFor(m_fieldShaders, *step.field);
            if (!shader->Ok())
                GV_LOG_WARN(kLogCategory, "lane %d: field node %s didn't compile: %s", m_id, step.field->node.c_str(), shader->Error().c_str());
            buffers.fields[step.field->node].Use(std::move(shader));
        }
    }
}

auto Lane::LastGoodShader(const std::filesystem::path& path) const -> std::shared_ptr<const isf::IsfShader>
{
    for (const auto& [id, hosted] : m_instances)
    {
        for (const std::vector<VideoStep>* steps : AllSteps(hosted.plan))
        {
            for (const auto& step : *steps)
            {
                const auto program = step.isf && step.isf->path == path ? m_programs.find(step.isf->shader) : m_programs.end();
                if (program != m_programs.end() && program->second->Ok())
                    return step.isf->shader;
            }
        }
    }
    return nullptr;
}

void Lane::DropUnusedPrograms()
{
    // A field shader only the cache holds is drawn by no Draw field.
    std::erase_if(m_fieldShaders, [](const auto& entry) { return entry.second.use_count() == 1; });
    std::erase_if(m_programs, [&](const auto& entry) {
        return std::none_of(m_instances.begin(), m_instances.end(), [&](const auto& hosted) {
            const auto all = AllSteps(hosted.second.plan);
            return std::any_of(all.begin(), all.end(), [&](const std::vector<VideoStep>* steps) {
                return DrawsIsf(*steps, [&](const IsfStep& isf) { return isf.shader == entry.first; });
            });
        });
    });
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

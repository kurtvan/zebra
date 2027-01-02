// A lane: one worker thread with its own GL context, hosting scenes' projectM instances. This file
// is its public face (jobs queued from the main thread) and the job loop; preparing (LanePrepare),
// the live tick (LaneTick) and drawing (LaneDraw, LaneTextures, LaneShaders) live beside it.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

namespace {

/// Frees the buffers of the ISF, Camera, Draw field, Particles, Text and Push picture nodes `plan`
/// no longer draws. A Text that waits for a cut keeps its letters.
void DropBuffersOfUndrawnNodes(IsfNodeBuffers& buffers, const LanePlan& plan)
{
    const auto undrawn = [&](const auto& entry) { return !DrawsNode(plan, entry.first); };

    std::erase_if(buffers, undrawn);
    std::erase_if(buffers.cameras, undrawn);
    std::erase_if(buffers.fields, undrawn);
    std::erase_if(buffers.particles, undrawn);
    std::erase_if(buffers.pushes, undrawn);

    const auto unwanted = [&](const auto& entry) {
        const bool isWaiting =
            std::ranges::count(plan.waitingTexts, entry.first, &TextStep::node) > 0;
        return undrawn(entry) && !isWaiting;
    };

    std::erase_if(buffers.texts, unwanted);
}

} // namespace

Lane::Lane(int id,
           SDL_Window* window,
           SDL_GLContext context,
           EventSink sink,
           std::shared_ptr<ImageTextures> images,
           std::shared_ptr<NodePictures> pictures)
    : m_id(id)
    , m_window(window)
    , m_context(context)
    , m_sink(std::move(sink))
    , m_images(std::move(images))
    , m_nodePictures(std::move(pictures))
{
    m_thread = std::thread([this] { RunJobLoop(); });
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

void Lane::Configure(int width,
                     int height,
                     std::vector<std::string> texturePaths,
                     int presetFps,
                     bool waitForLetters)
{
    Job job;
    job.type = Job::Type::Configure;
    job.width = width;
    job.height = height;
    job.texturePaths = std::move(texturePaths);
    job.presetFps = presetFps;
    job.waitForLetters = waitForLetters;
    Push(std::move(job), true);
}

void Lane::Prepare(InstanceId instance,
                   int scene,
                   std::string presetPath,
                   LanePlan plan,
                   bool priority)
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
        const auto queued = FindQueuedPrepare(instance);

        if (queued != m_jobs.end())
        {
            m_jobs.erase(queued);
            return;
        }

        m_released.insert(instance);

        if (m_live == instance)
            m_live = 0;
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
        const auto queued = FindQueuedPrepare(instance);

        if (queued != m_jobs.end())
        {
            queued->plan = std::move(plan);
            return;
        }

        // An undrawn tick has the frames of the videos the old plan draws.
        if (instance == m_live)
            DropUndrawnTick();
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

auto Lane::CancelQueued() -> CancelledJobs
{
    CancelledJobs cancelled;
    std::lock_guard<std::mutex> lock(m_mutex);

    for (auto it = m_jobs.begin(); it != m_jobs.end();)
    {
        const bool isPrepare = it->type == Job::Type::Prepare;
        const bool isWarm = it->type == Job::Type::Warm;

        if (!isPrepare && !isWarm)
        {
            ++it;
            continue;
        }

        if (isPrepare)
            cancelled.first.push_back(it->instance);
        else
            cancelled.second.emplace_back(it->scene, it->presetPath);

        it = m_jobs.erase(it);
    }

    return cancelled;
}

void Lane::DropUndrawnTick()
{
    const bool hasSignals = m_pendingTick.has && !m_pendingTick.signals.empty();

    if (hasSignals)
        m_pendingTick.missedSignals.push_back(std::exchange(m_pendingTick.signals, {}));

    m_pendingTick.has = false;
}

void Lane::SetLive(InstanceId instance)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    if (instance == m_live)
        return;

    m_live = instance;

    // An undrawn tick has the signals of the scene before: only its audio still counts.
    m_pendingTick.has = false;
    m_pendingTick.signals.clear();
    m_pendingTick.missedSignals.clear();
}

void Lane::Tick(HeardAudio audio,
                long long tick,
                SceneVideoFrames videos,
                model::SignalValues signals,
                double seconds,
                FrameStamps stamps)
{
    {
        std::lock_guard<std::mutex> lock(m_mutex);

        DropUndrawnTick();
        m_pendingTick.has = true;

        for (auto& [key, chunk] : audio)
        {
            const bool heardSomething = chunk && !chunk->empty();

            if (heardSomething)
                m_pendingTick.audio[key].push_back(std::move(chunk));
        }

        m_pendingTick.tick = tick;
        m_pendingTick.videos = std::move(videos);
        m_pendingTick.signals = std::move(signals);
        m_pendingTick.seconds = seconds;
        m_pendingTick.stamps = stamps;
    }

    m_cv.notify_one();
}

auto Lane::TakeLatest() -> PublishedFrame
{
    std::lock_guard<std::mutex> lock(m_publishMutex);

    if (m_publishedTaken)
        return {};

    m_publishedTaken = true;
    return m_published;
}

auto Lane::WaitForTick(long long tick, std::chrono::steady_clock::time_point deadline) -> bool
{
    std::unique_lock<std::mutex> lock(m_publishMutex);

    return m_tickFinished.wait_until(lock, deadline, [&] { return m_finishedTick >= tick; });
}

void Lane::NoteTickFinished(long long tick)
{
    {
        std::lock_guard<std::mutex> lock(m_publishMutex);
        m_finishedTick = tick;
    }

    m_tickFinished.notify_all();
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

auto Lane::ParticlesAlive(const std::string& node) const -> std::optional<int>
{
    std::lock_guard<std::mutex> lock(m_publishMutex);
    const auto counted = m_particlesAlive.find(node);

    return counted != m_particlesAlive.end() ? std::optional(counted->second) : std::nullopt;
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

        // A newer plan for the same instance replaces one not applied yet.
        if (job.type == Job::Type::SetPlan)
        {
            std::erase_if(m_jobs, [&](const Job& queued) {
                return queued.type == Job::Type::SetPlan && queued.instance == job.instance;
            });
        }

        // Quick jobs stay at the front in the order they came, ahead of everything else.
        const auto firstSlowJob = std::find_if(m_jobs.begin(), m_jobs.end(),
                                               [](const Job& queued) { return !IsQuick(queued); });
        const auto where = front ? firstSlowJob : m_jobs.end();

        m_jobs.insert(where, std::move(job));
    }

    m_cv.notify_one();
}

auto Lane::FindQueuedPrepare(InstanceId instance) -> std::deque<Job>::iterator
{
    return std::find_if(m_jobs.begin(), m_jobs.end(), [&](const Job& job) {
        return job.type == Job::Type::Prepare && job.instance == instance;
    });
}

void Lane::RunJobLoop()
{
    profiler::NameThisThread("Lane " + std::to_string(m_id));
    const bool madeCurrent = SDL_GL_MakeCurrent(m_window, m_context) == 0;

    if (!madeCurrent)
    {
        GV_LOG_ERROR(kLogCategory, "lane %d: could not make its GL context current: %s", m_id,
                     SDL_GetError());
    }

    m_chain = std::make_unique<VideoChain>();
    m_chain->DrawImagesFrom(m_images.get());
    m_stepPictures = std::make_unique<StepPictures>(*m_chain, m_nodePictures);
    m_chain->CopyStepsWith(m_stepPictures.get());

    while (true)
    {
        Work work = WaitForWork();

        if (!work.job)
        {
            const long long tick = work.tick.tick;
            DrawLiveFrame(std::move(work.tick));
            NoteTickFinished(tick);
            continue;
        }

        const bool shuttingDown = work.job->type == Job::Type::Shutdown;
        RunJob(*work.job);
        ReportCacheSizes();

        if (shuttingDown)
            return;
    }
}

void Lane::ReportCacheSizes()
{
    m_programsGauge.Set(static_cast<double>(m_programs.size()));
    const size_t fieldShaders =
        m_fieldShaders.size() + m_cameraShaders.size() + m_pushShaders.size();
    m_fieldShadersGauge.Set(static_cast<double>(fieldShaders));
}

auto Lane::WaitForWork() -> Work
{
    std::unique_lock<std::mutex> lock(m_mutex);
    m_cv.wait(lock, [this] { return m_pendingTick.has || !m_jobs.empty(); });

    // Ticks first: the live scene must never wait behind preparation work. Quick jobs (edits,
    // releases) still go before a pending tick: a frame slower than the tick interval always
    // leaves one pending.
    const bool quickJobWaiting = !m_jobs.empty() && IsQuick(m_jobs.front());
    const bool drawTick = m_pendingTick.has && !quickJobWaiting;

    Work work;

    if (drawTick)
    {
        work.tick = std::move(m_pendingTick);
        work.tick.live = m_live;
        m_pendingTick = {};
        return work;
    }

    work.job = std::move(m_jobs.front());
    m_jobs.pop_front();
    return work;
}

/// The trace's name for a job of `type`.
auto Lane::ZoneNameOf(Job::Type type) -> const char*
{
    switch (type)
    {
        case Job::Type::Prepare:
            return "Lane job: prepare scene";
        case Job::Type::Warm:
            return "Lane job: warm up preset";
        case Job::Type::Release:
            return "Lane job: release scene";
        case Job::Type::Configure:
            return "Lane job: configure";
        case Job::Type::SetPlan:
            return "Lane job: set plan (compile)";
        case Job::Type::ResetShader:
            return "Lane job: reset shader";
        case Job::Type::Shutdown:
            return "Lane job: shut down";
    }
    return "Lane job";
}

void Lane::RunJob(const Job& job)
{
    profiler::Zone zone(ZoneNameOf(job.type));

    switch (job.type)
    {
        case Job::Type::Prepare:
            PrepareSceneInstance(job, true);
            break;
        case Job::Type::Warm:
            PrepareSceneInstance(job, false);
            break;
        case Job::Type::Release:
            ReleaseInstance(job.instance);
            break;
        case Job::Type::Configure:
            ApplySettings(job);
            break;
        case Job::Type::SetPlan:
            ApplyPlan(job.instance, job.plan);
            break;
        case Job::Type::ResetShader:
            ResetShaderBuffers(job.instance, job.node);
            break;
        case Job::Type::Shutdown:
            ShutDown();
            break;
    }
}

void Lane::ApplyPlan(InstanceId instance, const LanePlan& plan)
{
    const auto found = m_instances.find(instance);

    if (found == m_instances.end())
        return;

    Hosted& hosted = found->second;

    profiler::RunInZone("Lane: compile shaders", [&] {
        CompileShaders(plan);
        CompileFieldShaders(plan, hosted.buffers);
        CompileCameraShaders(plan, hosted.buffers);
        CompilePicturePushShaders(plan, hosted.buffers);
    });

    Rechain(instance, hosted, plan);
    hosted.plan = plan;

    RestoreTextures(instance, plan.branches, plan.feeds, hosted.textures);
    DropBuffersOfUndrawnNodes(hosted.buffers, plan);
    KeepWaitingLettersReady(plan, hosted.buffers, m_width);
    DropUnusedPrograms();
}

void Lane::ResetShaderBuffers(InstanceId instance, const std::string& node)
{
    const auto hosted = m_instances.find(instance);

    if (hosted == m_instances.end())
        return;

    IsfNodeBuffers& buffers = hosted->second.buffers;
    const auto nodeBuffers = buffers.find(node);

    if (nodeBuffers == buffers.end())
        return;

    nodeBuffers->second.Clear();
}

void Lane::ShutDown()
{
    for (auto& [id, hosted] : m_instances)
        DestroyHosted(hosted);

    m_instances.clear();
    m_programs.clear();
    m_fieldShaders.clear();
    m_cameraShaders.clear();
    m_pushShaders.clear();
    m_picturePushShaders.clear();

    if (m_placeholderVideo != 0)
        gl::DeleteTextures(1, &m_placeholderVideo);

    const bool onlyLaneWithImages = m_images.use_count() == 1; // else the engine frees them

    if (onlyLaneWithImages)
        m_images->DeleteTextures();

    m_stepPictures.reset();

    if (m_nodePictures.use_count() == 1) // else the engine frees them
        m_nodePictures->DeleteTextures();

    m_chain.reset();
    m_costs.Release();
    DiscardPublishedFrame();
    DestroyTargets();

    if (m_timerQuery[0] != 0)
        gl::DeleteQueries(kSlots, m_timerQuery);

    glFinish();
    SDL_GL_MakeCurrent(m_window, nullptr);
}

} // namespace gv::engine

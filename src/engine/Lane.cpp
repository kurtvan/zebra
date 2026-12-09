// A lane: one worker thread with its own GL context, hosting a scene's projectM instances. This file is
// its public face (jobs queued from the main thread) and the job loop; preparing (LanePrepare.cpp), the
// live tick (LaneTick.cpp) and drawing (LaneDraw.cpp, LaneTextures.cpp, LaneShaders.cpp) live beside it.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <algorithm>

namespace gv::engine {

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

} // namespace gv::engine

// The live tick on a lane: every hosted preset hears its audio, and the live scene draws one frame into a
// slot texture and publishes it, with a fence, for the output thread.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "engine/LaneShared.hpp"

#include <thread>

namespace gv::engine {

namespace {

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

} // namespace

auto Lane::ClockSeconds() const -> double
{
    // The engine clock (live or stepped), as of the newest tick. Warm-up frames between ticks reuse it.
    return m_tickSeconds;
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

} // namespace gv::engine

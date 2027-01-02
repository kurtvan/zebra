// The live tick on a lane: every hosted preset hears its audio, and the live scene draws one frame
// into a slot texture and publishes it, with a fence, for the output thread.

#include "engine/Lane.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"
#include "engine/LaneShared.hpp"

#include <thread>
#include <utility>

namespace gv::engine {

namespace {

void AddPcm(projectm_handle instance, const std::vector<float>& samples)
{
    const size_t maxFrames = projectm_pcm_get_max_samples();
    const size_t frames = samples.size() / 2;

    for (size_t offset = 0; offset < frames; offset += maxFrames)
    {
        const size_t count = std::min(maxFrames, frames - offset);
        projectm_pcm_add_float(instance, samples.data() + offset * 2,
                               static_cast<unsigned int>(count), PROJECTM_STEREO);
    }
}

/// A preset hears what's wired into it, by LanePlan::audio `key`: nothing with no preset, or no
/// audio this tick.
void FeedPresetAudio(projectm_handle preset,
                     const std::map<std::string, std::vector<PcmChunk>>& audio,
                     const std::string& key)
{
    const auto heard = audio.find(key);

    if (preset == nullptr || heard == audio.end())
        return;

    for (const auto& chunk : heard->second)
        AddPcm(preset, *chunk);
}

/// Waits (on the GPU) until the producer finished writing the frames of the videos `plan` draws.
/// Returns their textures.
auto WaitForVideos(const LanePlan& plan, const SceneVideoFrames& videos) -> VideoTextures
{
    GV_ZONE("Lane: wait for video fence");
    VideoTextures textures;

    for (const std::string& node : plan.videoNodes)
    {
        const auto video = videos.find(node);
        const bool hasFrame = video != videos.end() && video->second.texture != 0;

        if (!hasFrame)
            continue;

        const auto& [texture, fence] = video->second;
        textures[node] = texture;

        if (fence != nullptr && glIsSync(fence))
            glWaitSync(fence, 0, GL_TIMEOUT_IGNORED);
    }

    return textures;
}

} // namespace

auto Lane::ClockSeconds() const -> double
{
    // The engine clock (live or stepped), as of the newest tick. Warm-up frames between ticks
    // reuse it.
    return m_tickSeconds;
}

void Lane::DrawLiveFrame(PendingTick tick)
{
    GV_ZONE("Lane: live frame");
    tick.stamps.drawStartNs = profiler::NowNs();
    m_tickSeconds = tick.seconds;
    const InstanceId live = tick.live;
    m_missedSignals = std::move(tick.missedSignals);
    FeedTickAudio(tick.audio);

    if (live != m_renderedLive)
        StartLiveInstance(live, tick.seconds);

    const auto hosted = m_instances.find(live);
    if (hosted == m_instances.end())
        return;

    SleepForTestDelay();

    const auto start = Clock::now();
    AdvanceShaderClock(tick.seconds);
    const int slot = std::exchange(m_nextSlot, (m_nextSlot + 1) % kSlots);
    const VideoTextures videos = WaitForVideos(hosted->second.plan, tick.videos);

    const float aspect = static_cast<float>(m_width) / static_cast<float>(m_height);
    m_stepPictures->StartFrame(hosted->second.plan.scene, live, aspect);
    DrawTimedLiveScene(hosted->second, videos, tick.signals, slot);
    m_stepPictures->FinishFrame();
    CountParticles(hosted->second.buffers.particles);
    CopyAskedDots(hosted->second);
    HandOffFrame({m_slotTexture[slot], nullptr, tick.tick, live, tick.stamps}, start);
}

/// One frame in NodeCostMeter::kEveryFrames times each node's steps. The others are timed whole
/// on the GPU, unless that slot's last time is still unread: GL can't time both at once.
void Lane::DrawTimedLiveScene(Hosted& hosted,
                              const VideoTextures& videos,
                              const model::SignalValues& signals,
                              int slot)
{
    ReadFinishedGpuTimes();
    const bool measuresNodes = m_costs.StartFrame(m_renderedLive);
    const bool timesFrame = !measuresNodes && !m_queryPending[slot];

    if (timesFrame)
    {
        m_querySentNs[slot] = profiler::NowNs();
        glBeginQuery(GL_TIME_ELAPSED, m_timerQuery[slot]);
    }

    m_chain->MeasureStepsWith(&m_costs);
    DrawLiveScene(hosted, videos, signals, {m_slotTexture[slot], m_slotFbo[slot]});
    m_costs.EndFrame();

    if (!timesFrame)
        return;

    glEndQuery(GL_TIME_ELAPSED);
    m_queryPending[slot] = true;
}

void Lane::CountParticles(const scene3d::ParticleSystems& particles)
{
    std::lock_guard<std::mutex> lock(m_publishMutex);
    std::erase_if(m_particlesAlive,
                  [&](const auto& counted) { return !particles.contains(counted.first); });

    for (const auto& [node, system] : particles)
        m_particlesAlive[node] = system.AliveOrRefused();
}

void Lane::CopyAskedDots(const Hosted& hosted)
{
    ParticleCopies& copies = m_nodePictures->Dots();
    const ParticleCopies::Asked asked = copies.TakeAsks(hosted.plan.scene);

    if (asked.nodes.empty())
        return;

    // One that no Camera sees any more has none: that's an answer too, in place of its last copy.
    const scene3d::ParticleSystems& systems = hosted.buffers.particles;
    scene3d::DotsByNode copied;
    for (const std::string& node : asked.nodes)
    {
        const auto system = systems.find(node);
        copied[node] = system != systems.end() ? copies.Copy(system->second) : nullptr;
    }

    GLsync fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0); // HandOffFrame flushes it
    copies.Publish(hosted.plan.scene, asked.show, std::move(copied), fence);
}

/// Fences the drawn frame and publishes it for the output thread to take, with how long it took
/// since `start`.
void Lane::HandOffFrame(PublishedFrame frame, std::chrono::steady_clock::time_point start)
{
    GV_ZONE("Lane: hand-off (fence, flush, publish)");
    frame.fence = gl::FenceSync(GL_SYNC_GPU_COMMANDS_COMPLETE, 0);
    glFlush();

    const double renderMs = MillisecondsSince(start);
    frame.publishedNs = profiler::NowNs();
    PublishFrame(frame, renderMs);
    m_frames.EndFrame(renderMs);
}

void Lane::FeedTickAudio(const TickAudio& audio)
{
    GV_ZONE("Lane: feed audio to presets");

    // Each preset (the top one and those chained into it) hears what's wired into it.
    for (auto& [id, hosted] : m_instances)
    {
        FeedPresetAudio(hosted.handle, audio, hosted.plan.audio);

        for (size_t i = 0; i < hosted.chain.size() && i < hosted.plan.chain.size(); ++i)
            FeedPresetAudio(hosted.chain[i].handle, audio, hosted.plan.chain[i].audio);
    }
}

void Lane::StartLiveInstance(InstanceId live, double seconds)
{
    // An untaken frame belongs to the old one.
    DiscardPublishedFrame();
    m_frames.Pause();
    m_renderedLive = live;

    // Fresh on entry: its shaders' TIME starts at 0 (their buffers were cleared when it was
    // prepared).
    m_shaderTime.Restart(seconds);
    m_isfClock.time = 0.f;

    // Nor do its signals follow on from those of the scene drawn here before, whose nodes may have
    // the same ids.
    m_drawnSignals.clear();
}

void Lane::SleepForTestDelay() const
{
    const int delay = m_tickDelayMs.load();

    if (delay <= 0)
        return;

    std::this_thread::sleep_for(std::chrono::milliseconds(delay));
}

void Lane::AdvanceShaderClock(double seconds)
{
    m_shaderTime.Advance(seconds);
    m_isfClock.timeDelta = static_cast<float>(m_shaderTime.Delta());
    m_isfClock.time = static_cast<float>(m_shaderTime.Time());
    m_isfClock.date = isf::DateOf(std::chrono::system_clock::now());

    // An ISF node feeding several places draws once (IsfBuffers::Render).
    m_isfClock.frame = m_isfClock.frameIndex;
}

void Lane::ReadFinishedGpuTimes()
{
    for (int slot = 0; slot < kSlots; ++slot)
    {
        if (!m_queryPending[slot])
            continue;

        GLint available = 0;
        glGetQueryObjectiv(m_timerQuery[slot], GL_QUERY_RESULT_AVAILABLE, &available);

        if (!available)
            continue;

        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(m_timerQuery[slot], GL_QUERY_RESULT, &nanoseconds);
        m_queryPending[slot] = false;

        m_gpuTrack.Record("Lane: live frame", m_querySentNs[slot], nanoseconds);
        const double gpuMs = static_cast<double>(nanoseconds) / 1.0e6;
        m_gpuGauge.Set(gpuMs);

        std::lock_guard<std::mutex> lock(m_publishMutex);
        m_liveGpuMs = m_liveGpuMs * 0.9 + gpuMs * 0.1;
    }
}

void Lane::DrawLiveScene(Hosted& hosted,
                         const VideoTextures& videos,
                         const model::SignalValues& signals,
                         RenderTarget frame)
{
    for (const auto& [node, video] : videos)
        m_stepPictures->Copy(node, video, PictureAlpha::Opaque);

    // No preset: prepared as a picture, or an edit may have left it nothing to show.
    const bool hasPreset = hosted.handle != nullptr && !hosted.plan.picture;

    if (hasPreset)
        RenderPresets(hosted, videos, false, signals, frame);
    else
        DrawPicture(hosted, videos, false, signals, frame.fbo);

    EndFrameOfKept(hosted.buffers);
    KeepWaitingLettersReady(hosted.plan, hosted.buffers, m_width);

    m_stepPictures->Copy(kFinishedPicture, frame.texture, PictureAlpha::Opaque);
    m_isfClock.frameIndex++;
    m_drawnSignals = signals;
    m_missedSignals.clear();
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

void Lane::PublishFrame(PublishedFrame frame, double renderMs)
{
    std::lock_guard<std::mutex> lock(m_publishMutex);

    DeleteUntakenFence();
    m_published = frame;
    m_publishedTaken = false;
    m_liveRenderMs = m_liveRenderMs * 0.9 + renderMs * 0.1;
}

void Lane::DiscardPublishedFrame()
{
    std::lock_guard<std::mutex> lock(m_publishMutex);

    DeleteUntakenFence();
    m_published = {};
    m_publishedTaken = true;
}

void Lane::DeleteUntakenFence()
{
    const bool untaken = m_published.fence != nullptr && !m_publishedTaken;

    if (untaken)
        gl::DeleteSync(m_published.fence);
}

} // namespace gv::engine

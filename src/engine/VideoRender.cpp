// The offline video render: a stepped engine clock, one waited-for frame per tick (see VideoRender.hpp).

#include "engine/VideoRender.hpp"

#include "common/log.hpp"
#include "common/metrics/GlObjects.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <thread>

namespace gv::engine {

namespace {

constexpr const char* kLogCategory = "render";
constexpr auto kSceneTimeout = std::chrono::seconds(120); //!< Loading a scene's presets and shaders.
constexpr auto kFrameTimeout = std::chrono::seconds(60);  //!< Drawing one frame, however heavy.
constexpr long long kAudioLeadFrames = 60;                //!< How far the sound runs ahead of the picture.

using Clock = std::chrono::steady_clock;

} // namespace

auto VideoFrameCount(double seconds, int fps) -> long long
{
    const double frames = std::max(0.0, seconds) * std::max(1, fps);
    return std::max(1LL, static_cast<long long>(std::ceil(frames - kClockTolerance)));
}

auto AudioSpanOfFrame(long long frame, int fps, int sampleRate) -> FrameSpan
{
    // Whole numbers: frame n starts at floor(n * rate / fps), so the spans tile the timeline exactly.
    const auto at = [&](long long n) { return static_cast<int64_t>(n) * sampleRate / std::max(1, fps); };
    return {at(frame), at(frame + 1) - at(frame)};
}

auto TimelineEndSeconds(const model::Timeline& timeline, const model::ClipAudio& audio, int sampleRate) -> double
{
    double end = 0.0;
    for (const auto& track : timeline.tracks)
    {
        for (const auto& clip : track.clips)
        {
            const auto frames = static_cast<double>(audio(clip.path).size() / 2); // whole stereo frames
            const double fileSeconds = frames / sampleRate;
            end = std::max(end, clip.start + std::max(0.0, fileSeconds - clip.trimIn - clip.trimOut));
        }
    }
    return end;
}

auto SceneAtSeconds(const model::Performance& performance, double seconds, int fallback) -> int
{
    const std::string cued = model::CuedScene(performance.timeline, seconds + kClockTolerance);
    const auto it = std::find_if(performance.scenes.begin(), performance.scenes.end(), [&](const model::Scene& scene) { return scene.id == cued; });
    return it != performance.scenes.end() ? static_cast<int>(it - performance.scenes.begin()) : fallback;
}

VideoRender::VideoRender(RenderSettings settings, model::Performance performance, model::ClipAudio audio, FrameSink frames, AudioSink sound)
    : m_settings(settings)
    , m_performance(std::move(performance))
    , m_audio(std::move(audio))
    , m_frames(std::move(frames))
    , m_sound(std::move(sound))
    , m_startFrame(std::llround(std::max(0.0, settings.startSeconds) * settings.sampleRate))
    , m_frameCount(VideoFrameCount(settings.seconds, settings.fps))
{
}

VideoRender::~VideoRender()
{
    if (m_readFbo != 0)
        gl::DeleteFramebuffers(1, &m_readFbo);
    if (m_pixelBuffers[0] != 0)
        gl::DeleteBuffers(2, m_pixelBuffers);
    m_engine.reset(); // joins the lanes
}

auto VideoRender::Start(VideoProvider* video, int lanes) -> bool
{
    m_engine = std::make_unique<Engine>();
    // Set before any lane exists, so every preset starts at clock 0 knowing the render's frame rate.
    m_engine->SetRenderSize(m_settings.width, m_settings.height);
    m_engine->SetPresetFps(m_settings.fps);
    m_engine->SetPrewarm(false);
    m_engine->FreezeShaderReloads(true);
    m_engine->WaitForLetters(true);
    m_engine->SeedShuffle(m_settings.shuffleSeed);
    m_engine->SetSampleRate(m_settings.sampleRate);
    m_engine->SetVideoProvider(video);
    m_video = video;
    if (!m_engine->Start(lanes, PoolConfig{lanes, 0, lanes - 1}))
        return Fail("The video render couldn't start (see the log).");
    m_engine->LoadPerformance(m_performance);
    gl::GenFramebuffers(1, &m_readFbo);
    GV_LOG_INFO(kLogCategory, "rendering %lld frames at %dx%d, %d fps", m_frameCount, m_settings.width, m_settings.height, m_settings.fps);
    return GoLiveAndWait(SceneAtSeconds(m_performance, m_settings.startSeconds, m_settings.scene));
}

auto VideoRender::RenderNextFrame() -> bool
{
    if (!m_error.empty() || m_frame >= m_frameCount || !m_engine || !FollowCues())
        return false;
    const TrackAudio tracks{&m_performance.timeline, m_audio, m_settings.sampleRate, TimelineSpanOfFrame(m_frame)};
    const long long tick = m_engine->TickCount();
    m_engine->Tick(m_clock, nullptr, 0, 1.f, &tracks);
    if (!WaitForFrame(tick) || !SendAudioUpTo(std::min(m_frameCount, m_frame + kAudioLeadFrames)) || !ReadBackFrame())
        return false;
    m_clock.Advance(1.0 / m_settings.fps);
    return ++m_frame < m_frameCount;
}

auto VideoRender::FollowCues() -> bool
{
    const int scene = SceneAtSeconds(m_performance, m_settings.startSeconds + m_clock.Seconds(), m_scene);
    return scene == m_scene || GoLiveAndWait(scene);
}

auto VideoRender::GoLiveAndWait(int index) -> bool
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
        return Fail("The show has no scene to render.");
    const auto& shown = m_performance.scenes[static_cast<size_t>(index)];
    const std::string& name = shown.DisplayName();
    if (m_video != nullptr)
        m_video->OnTrigger(index, shown.StartEntry(),
                           m_engine->LiveScene()); // as the app does live: a video may restart
    m_engine->Trigger(index);
    const auto deadline = Clock::now() + kSceneTimeout;
    while (m_engine->LiveScene() != index || m_engine->PendingScene() >= 0)
    {
        const auto state = m_engine->Scene(index).state;
        if (state == ScenePool::State::Failed || state == ScenePool::State::Unusable)
            return Fail("Scene \"" + name + "\" can't be rendered: something it draws from is missing or didn't load.");
        if (Clock::now() > deadline)
            return Fail("Scene \"" + name + "\" took too long to load.");
        std::this_thread::sleep_for(std::chrono::milliseconds(2));
        m_engine->ApplyLaneEvents();
    }
    m_scene = index;
    GV_LOG_INFO(kLogCategory, "frame %lld: scene %d (%s) is live", m_frame, index, name.c_str());
    return true;
}

auto VideoRender::WaitForFrame(long long tick) -> bool
{
    const auto deadline = Clock::now() + kFrameTimeout;
    while (true)
    {
        m_engine->Present();
        if (m_engine->LastPresentedTick() >= tick)
            return true;
        if (Clock::now() > deadline)
            return Fail("Frame " + std::to_string(m_frame + 1) + " took over a minute to draw.");
        std::this_thread::sleep_for(std::chrono::microseconds(200));
    }
}

auto VideoRender::TimelineSpanOfFrame(long long frame) const -> FrameSpan
{
    const FrameSpan span = AudioSpanOfFrame(frame, m_settings.fps, m_settings.sampleRate);
    return {m_startFrame + span.first, span.count};
}

auto VideoRender::ReadBackFrame() -> bool
{
    if (!m_settings.asyncReadback)
    {
        m_glRows.resize(static_cast<size_t>(m_settings.width) * 4 * static_cast<size_t>(m_settings.height));
        BindPresentedForRead();
        glReadPixels(0, 0, m_settings.width, m_settings.height, GL_BGRA, GL_UNSIGNED_BYTE, m_glRows.data());
        glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
        return SendRows(m_glRows.data(), m_frame);
    }
    // Frame n's copy is collected while frame n + 1 draws; the last frame waits for its own.
    QueueReadback(m_frame);
    if (m_frame > 0 && !SendQueuedFrame(m_frame - 1))
        return false;
    return m_frame + 1 < m_frameCount || SendQueuedFrame(m_frame);
}

void VideoRender::QueueReadback(long long frame)
{
    const auto bytes = static_cast<GLsizeiptr>(m_settings.width) * 4 * m_settings.height;
    if (m_pixelBuffers[0] == 0)
    {
        gl::GenBuffers(2, m_pixelBuffers);
        for (const GLuint buffer : m_pixelBuffers)
        {
            glBindBuffer(GL_PIXEL_PACK_BUFFER, buffer);
            glBufferData(GL_PIXEL_PACK_BUFFER, bytes, nullptr, GL_STREAM_READ);
        }
    }
    BindPresentedForRead();
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_pixelBuffers[frame % 2]);
    glReadPixels(0, 0, m_settings.width, m_settings.height, GL_BGRA, GL_UNSIGNED_BYTE, nullptr); // into the buffer
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
}

auto VideoRender::SendQueuedFrame(long long frame) -> bool
{
    const auto bytes = static_cast<GLsizeiptr>(m_settings.width) * 4 * m_settings.height;
    glBindBuffer(GL_PIXEL_PACK_BUFFER, m_pixelBuffers[frame % 2]);
    const auto* rows = static_cast<const std::uint8_t*>(glMapBufferRange(GL_PIXEL_PACK_BUFFER, 0, bytes, GL_MAP_READ_BIT));
    const bool sent = rows != nullptr ? SendRows(rows, frame) : Fail("Frame " + std::to_string(frame + 1) + " couldn't be read back.");
    if (rows != nullptr)
        glUnmapBuffer(GL_PIXEL_PACK_BUFFER);
    glBindBuffer(GL_PIXEL_PACK_BUFFER, 0);
    return sent;
}

auto VideoRender::SendRows(const std::uint8_t* bottomUp, long long frame) -> bool
{
    const auto row = static_cast<size_t>(m_settings.width) * 4;
    const auto height = static_cast<size_t>(m_settings.height);
    m_pixels.resize(row * height);
    for (size_t y = 0; y < height; ++y) // GL rows go up
        std::copy_n(bottomUp + (height - 1 - y) * row, row, m_pixels.begin() + static_cast<std::ptrdiff_t>(y * row));
    return m_frames(m_pixels, frame) || Fail("The video file couldn't take frame " + std::to_string(frame + 1) + ".");
}

void VideoRender::BindPresentedForRead()
{
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_engine->PresentedTexture(), 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
}

auto VideoRender::SendAudioUpTo(long long frame) -> bool
{
    if (frame <= m_audioSent)
        return true;
    const int64_t first = AudioSpanOfFrame(m_audioSent, m_settings.fps, m_settings.sampleRate).first; // in the video
    const int64_t end = AudioSpanOfFrame(frame, m_settings.fps, m_settings.sampleRate).first;
    std::vector<float> stereo(static_cast<size_t>(end - first) * 2);
    model::Mix(m_performance.timeline, m_settings.sampleRate, m_startFrame + first, stereo, m_audio); // as heard; silent past the clips
    m_audioSent = frame;
    return m_sound(stereo, first, frame >= m_frameCount) || Fail("The video file couldn't take the sound.");
}

auto VideoRender::Fail(std::string message) -> bool
{
    if (m_error.empty())
    {
        m_error = std::move(message);
        GV_LOG_ERROR(kLogCategory, "%s", m_error.c_str());
    }
    return false;
}

} // namespace gv::engine

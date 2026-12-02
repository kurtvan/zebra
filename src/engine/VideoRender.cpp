// The offline video render: a stepped engine clock, one waited-for frame per tick (see VideoRender.hpp).

#include "engine/VideoRender.hpp"

#include "common/log.hpp"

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
    , m_frameCount(VideoFrameCount(settings.seconds, settings.fps))
{
}

VideoRender::~VideoRender()
{
    if (m_readFbo != 0)
        glDeleteFramebuffers(1, &m_readFbo);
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
    m_engine->SeedShuffle(m_settings.shuffleSeed);
    m_engine->SetSampleRate(m_settings.sampleRate);
    m_engine->SetVideoProvider(video);
    if (!m_engine->Start(lanes, PoolConfig{lanes, 0, lanes - 1}))
        return Fail("The video render couldn't start (see the log).");
    m_engine->LoadPerformance(m_performance);
    glGenFramebuffers(1, &m_readFbo);
    GV_LOG_INFO(kLogCategory, "rendering %lld frames at %dx%d, %d fps", m_frameCount, m_settings.width, m_settings.height, m_settings.fps);
    return GoLiveAndWait(SceneAtSeconds(m_performance, 0.0, m_settings.scene));
}

auto VideoRender::RenderNextFrame() -> bool
{
    if (!m_error.empty() || m_frame >= m_frameCount || !m_engine || !FollowCues())
        return false;
    const TrackAudio tracks{&m_performance.timeline, m_audio, m_settings.sampleRate, AudioSpanOfFrame(m_frame, m_settings.fps, m_settings.sampleRate)};
    const long long tick = m_engine->TickCount();
    m_engine->Tick(m_clock, nullptr, 0, 1.f, &tracks);
    if (!WaitForFrame(tick) || !SendAudioUpTo(std::min(m_frameCount, m_frame + kAudioLeadFrames)) || !SendFrame())
        return false;
    m_clock.Advance(1.0 / m_settings.fps);
    return ++m_frame < m_frameCount;
}

auto VideoRender::FollowCues() -> bool
{
    const int scene = SceneAtSeconds(m_performance, m_clock.Seconds(), m_scene);
    return scene == m_scene || GoLiveAndWait(scene);
}

auto VideoRender::GoLiveAndWait(int index) -> bool
{
    if (index < 0 || index >= static_cast<int>(m_performance.scenes.size()))
        return Fail("The show has no scene to render.");
    const std::string name = m_performance.scenes[static_cast<size_t>(index)].DisplayName();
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

auto VideoRender::SendFrame() -> bool
{
    const auto row = static_cast<size_t>(m_settings.width) * 4;
    m_pixels.resize(row * static_cast<size_t>(m_settings.height));
    glBindFramebuffer(GL_READ_FRAMEBUFFER, m_readFbo);
    glFramebufferTexture2D(GL_READ_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, m_engine->PresentedTexture(), 0);
    glPixelStorei(GL_PACK_ALIGNMENT, 4);
    glReadPixels(0, 0, m_settings.width, m_settings.height, GL_BGRA, GL_UNSIGNED_BYTE, m_pixels.data());
    glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
    for (size_t top = 0, bottom = static_cast<size_t>(m_settings.height) - 1; top < bottom; ++top, --bottom) // GL rows go up
        std::swap_ranges(m_pixels.begin() + static_cast<std::ptrdiff_t>(top * row), m_pixels.begin() + static_cast<std::ptrdiff_t>((top + 1) * row),
                         m_pixels.begin() + static_cast<std::ptrdiff_t>(bottom * row));
    return m_frames(m_pixels, m_frame) || Fail("The video file couldn't take frame " + std::to_string(m_frame + 1) + ".");
}

auto VideoRender::SendAudioUpTo(long long frame) -> bool
{
    if (frame <= m_audioSent)
        return true;
    const int64_t first = AudioSpanOfFrame(m_audioSent, m_settings.fps, m_settings.sampleRate).first;
    const int64_t end = AudioSpanOfFrame(frame, m_settings.fps, m_settings.sampleRate).first;
    std::vector<float> stereo(static_cast<size_t>(end - first) * 2);
    model::Mix(m_performance.timeline, m_settings.sampleRate, first, stereo, m_audio); // as heard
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

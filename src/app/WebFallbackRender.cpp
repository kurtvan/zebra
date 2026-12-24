// The fallback clip's render: a VideoRenderJob of one scene hearing a steady beat, started on the
// main thread (its windows must be made there) and run to the end on a thread of its own.

#include "app/WebFallbackRender.hpp"

#include "io/TestBeat.hpp"

#include <vector>

namespace gv::app {

namespace {

constexpr int kBeatSampleRate = 48000;
const std::filesystem::path kBeatClipPath = "steady-beat"; //!< Names the beat; no such file.

/// The steady beat, a second longer than the clip, and something that hands it out by path.
auto MakeSteadyBeatAudio() -> model::ClipAudio
{
    const auto frames = static_cast<size_t>((model::kFallbackClipSeconds + 1.0) * kBeatSampleRate);
    auto stereo = std::make_shared<std::vector<float>>(frames * 2);
    io::FillTestBeat(stereo->data(), frames, 0, kBeatSampleRate);

    return [stereo](const std::filesystem::path& path) -> std::span<const float> {
        if (path != kBeatClipPath)
            return {};
        return *stereo;
    };
}

/// `show` hearing only the steady beat: the web player's stand-in before any sound. No cues
/// either, so the scene stays on screen.
auto ShowHearingSteadyBeat(const model::Performance& show) -> model::Performance
{
    model::Track beat;
    beat.id = "steady-beat";
    beat.clips.push_back({.path = kBeatClipPath});

    model::Performance copy = show;
    copy.timeline = {};
    copy.timeline.tracks.push_back(beat);
    return copy;
}

auto FramesFor(const model::FallbackClipSettings& clip, int scene) -> engine::RenderSettings
{
    engine::RenderSettings frames;
    frames.width = clip.width;
    frames.height = clip.height;
    frames.fps = model::kFallbackClipFps;
    frames.seconds = model::kFallbackClipSeconds;
    frames.sampleRate = kBeatSampleRate;
    frames.scene = scene;
    return frames;
}

} // namespace

auto WebFallbackRender::Start(const std::filesystem::path& file,
                              const model::FallbackClipSettings& clip,
                              const model::Performance& show,
                              const std::string& sceneId,
                              std::string& error) -> std::unique_ptr<WebFallbackRender>
{
    auto render = std::unique_ptr<WebFallbackRender>(new WebFallbackRender());
    SDL_Window* editorWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext editorContext = SDL_GL_GetCurrentContext();
    if (!render->CreateContext(error))
    {
        SDL_GL_MakeCurrent(editorWindow, editorContext);
        return nullptr;
    }

    // The page plays it muted, so the beat is only heard by the scene, not written.
    const VideoFile video{
        .path = file,
        .codec = io::VideoCodec::H264,
        .bitRate = clip.bitRate,
        .withSound = false,
    };
    const auto frames = FramesFor(clip, show.SceneIndex(sceneId));
    const auto heard = ShowHearingSteadyBeat(show);
    render->m_job = VideoRenderJob::Start(video, frames, heard, MakeSteadyBeatAudio(), error);

    // The thread takes the render's context; the main thread goes back to the editor's.
    SDL_GL_MakeCurrent(editorWindow, editorContext);
    if (!render->m_job)
        return nullptr;

    render->m_thread = std::thread([raw = render.get()] { raw->RenderAllFrames(); });
    return render;
}

WebFallbackRender::~WebFallbackRender()
{
    // Not finished (the app is quitting): the thread stops at the next frame and deletes the
    // partial file.
    m_cancel = true;
    Finish();
}

auto WebFallbackRender::Finish() -> std::string
{
    if (m_thread.joinable())
        m_thread.join();

    const std::string error = m_job ? m_job->Error() : std::string();
    DestroyRender();
    return error;
}

auto WebFallbackRender::CreateContext(std::string& error) -> bool
{
    SDL_GL_SetAttribute(SDL_GL_SHARE_WITH_CURRENT_CONTEXT, 1);
    const Uint32 flags = SDL_WINDOW_OPENGL | SDL_WINDOW_HIDDEN;
    m_window = SDL_CreateWindow("fallback clip", 0, 0, 16, 16, flags);
    m_context = m_window != nullptr ? SDL_GL_CreateContext(m_window) : nullptr;
    if (m_context != nullptr)
        return true;

    error = std::string("Couldn't make a GL context to render it: ") + SDL_GetError();
    return false;
}

void WebFallbackRender::RenderAllFrames()
{
    SDL_GL_MakeCurrent(m_window, m_context);

    // Short slices, only so a quitting app needn't wait for the whole clip.
    constexpr double kSliceMs = 100.0;
    bool rendering = true;
    while (rendering && !m_cancel)
        rendering = m_job->RenderFor(kSliceMs);

    if (rendering)
        m_job->Cancel();

    SDL_GL_MakeCurrent(nullptr, nullptr);
    m_done = true;
}

void WebFallbackRender::DestroyRender()
{
    if (m_window == nullptr)
        return;

    SDL_Window* editorWindow = SDL_GL_GetCurrentWindow();
    SDL_GLContext editorContext = SDL_GL_GetCurrentContext();
    SDL_GL_MakeCurrent(m_window, m_context);
    m_job.reset();
    SDL_GL_MakeCurrent(editorWindow, editorContext);

    SDL_GL_DeleteContext(m_context);
    SDL_DestroyWindow(m_window);
    m_context = nullptr;
    m_window = nullptr;
}

} // namespace gv::app

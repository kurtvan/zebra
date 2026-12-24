// The fallback clip's render: a VideoRenderJob of one scene in silence, started on the
// main thread (its windows must be made there) and run to the end on a thread of its own.

#include "app/WebFallbackRender.hpp"

#include <span>

namespace gv::app {

namespace {

constexpr int kSampleRate = 48000;

/// `show` with nothing on the timeline: the render hears silence, as the web player does before
/// any sound, and with no cues the scene stays on screen.
auto ShowInSilence(const model::Performance& show) -> model::Performance
{
    model::Performance copy = show;
    copy.timeline = {};
    return copy;
}

/// There are no clips to hear, so there's no audio to hand out.
auto HandOutNoAudio(const std::filesystem::path&) -> std::span<const float>
{
    return {};
}

auto FramesFor(const model::FallbackClipSettings& clip, int scene) -> engine::RenderSettings
{
    engine::RenderSettings frames;
    frames.width = clip.width;
    frames.height = clip.height;
    frames.fps = model::kFallbackClipFps;
    frames.seconds = model::kFallbackClipSeconds;
    frames.sampleRate = kSampleRate;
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

    // The page plays it muted, so no sound is written.
    const VideoFile video{
        .path = file,
        .codec = io::VideoCodec::H264,
        .bitRate = clip.bitRate,
        .withSound = false,
    };
    const auto frames = FramesFor(clip, show.SceneIndex(sceneId));
    const auto silent = ShowInSilence(show);
    render->m_job = VideoRenderJob::Start(video, frames, silent, HandOutNoAudio, error);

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

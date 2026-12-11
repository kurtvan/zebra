// File > Render Video…: starting a render from the dialog's choices, running it a slice per
// editor frame, cancelling it, and telling the artist how it went. The render itself is
// VideoRenderJob.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "app/macos/Window.hpp"
#include "common/log.hpp"

#include <algorithm>
#include <cmath>

namespace gv::app {

namespace {

auto ToVideoCodec(RenderCodec codec) -> io::VideoCodec
{
    if (codec == RenderCodec::Hevc)
        return io::VideoCodec::Hevc;

    return io::VideoCodec::H264;
}

auto ToVideoQuality(RenderQuality quality) -> io::VideoQuality
{
    switch (quality)
    {
        case RenderQuality::Good:
            return io::VideoQuality::Good;
        case RenderQuality::Best:
            return io::VideoQuality::Best;
        case RenderQuality::High:
            break;
    }
    return io::VideoQuality::High;
}

} // namespace

void App::RenderVideo(const RenderChoices& choices)
{
    auto file = ChooseSaveFile("Render Video", m_document.Title() + ".mp4", "mp4",
                               m_settings.render.folder);

    if (!file)
        return;

    RememberRenderChoices(choices, file->parent_path());
    StartVideoRender(*file, choices);
}

void App::RememberRenderChoices(const RenderChoices& choices, const std::filesystem::path& folder)
{
    m_settings.render = RememberRender(choices, folder);
    SaveSettings();
}

void App::CancelVideoRender()
{
    if (!m_renderJob)
        return;

    m_renderJob->Cancel();
    m_renderJob.reset();
    m_renderOutcome = {.file = m_renderFile, .error = {}, .cancelled = true};

    const std::string name = m_renderFile.filename().string();
    AddMessage("Cancelled the video \"" + name + "\" and deleted its unfinished file.");
    GV_LOG_INFO(kLogCategory, "render to %s: cancelled", m_renderFile.c_str());
}

auto App::DecodedTimelineSeconds() -> double
{
    const auto& timeline = m_document.Get().timeline;
    m_clips.Request(timeline);
    m_clips.WaitUntilIdle();

    return engine::TimelineEndSeconds(timeline, m_clips.Lookup(), kPlaybackRate);
}

void App::StartVideoRender(const std::filesystem::path& file, const RenderChoices& choices)
{
    if (m_renderJob)
        return;

    DecodedTimelineSeconds();
    const engine::RenderSettings frames = RenderSettingsFor(choices);
    const VideoFile video{
        .path = file,
        .codec = ToVideoCodec(choices.codec),
        .quality = ToVideoQuality(choices.quality),
    };

    m_player.Pause();
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);

    std::string error;
    m_renderFile = file;
    m_renderJob = VideoRenderJob::Start(video, frames, m_document.Get(), m_clips.Lookup(), error);

    if (!m_renderJob)
    {
        ReportVideoRender(error);
        return;
    }

    const std::string seconds = std::to_string(std::lround(frames.seconds));
    const std::string name = file.filename().string();
    AddMessage("Rendering " + seconds + " s of video to \"" + name + "\"…");
}

auto App::RenderSettingsFor(const RenderChoices& choices) -> engine::RenderSettings
{
    const auto [loopStart, loopEnd] = m_player.Loop();
    const RenderSpan span = ChosenRenderSpan(choices, loopStart, loopEnd);

    const int liveScene = m_engine.LiveScene();
    const bool aSceneIsLive = liveScene >= 0;
    const int firstScene = aSceneIsLive ? liveScene : std::max(0, m_selectedScene);

    engine::RenderSettings frames;
    frames.width = m_engine.RenderWidth() & ~1; // the encoder wants even sizes
    frames.height = m_engine.RenderHeight() & ~1;
    frames.fps = choices.fps;
    frames.sampleRate = kPlaybackRate;
    frames.seconds = span.seconds;
    frames.startSeconds = span.start;
    frames.scene = firstScene;
    return frames;
}

auto App::ContinueVideoRender() -> GLuint
{
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);
    const bool stillRendering = m_renderJob->RenderFor(kRenderSliceMs);
    if (stillRendering)
        return m_renderJob->PreviewTexture();

    ReportVideoRender(m_renderJob->Error());
    m_renderJob.reset();
    return m_engine.Present();
}

void App::ReportVideoRender(const std::string& error)
{
    const bool saved = error.empty();
    const std::string name = m_renderFile.filename().string();
    m_renderOutcome = {.file = m_renderFile, .error = error, .cancelled = false};

    if (saved)
        AddMessage("Saved the video \"" + name + "\".");
    else
        AddMessage("The video wasn't saved: " + error);

    const char* result = saved ? "done" : error.c_str();
    GV_LOG_INFO(kLogCategory, "render to %s: %s", m_renderFile.c_str(), result);

    const bool smokeRun = !m_options.smokeRender.empty();
    if (smokeRun)
    {
        m_smokeOk = saved;
        return;
    }

    if (saved)
        ChimeAndBounceDockIcon();
}

} // namespace gv::app

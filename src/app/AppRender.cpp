// File > Render Video…: starting a render from the dialog's choices, running it a slice per
// editor frame, cancelling it, and telling the artist how it went.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "app/macos/Window.hpp"
#include "common/log.hpp"

namespace gv::app {

namespace {

auto ToVideoCodec(gv::app::RenderCodec codec) -> gv::io::VideoCodec
{
    return codec == gv::app::RenderCodec::Hevc ? gv::io::VideoCodec::Hevc : gv::io::VideoCodec::H264;
}

auto ToVideoQuality(gv::app::RenderQuality quality) -> gv::io::VideoQuality
{
    switch (quality)
    {
        case gv::app::RenderQuality::Good:
            return gv::io::VideoQuality::Good;
        case gv::app::RenderQuality::Best:
            return gv::io::VideoQuality::Best;
        case gv::app::RenderQuality::High:
            break;
    }
    return gv::io::VideoQuality::High;
}


} // namespace

void App::RenderVideo(const gv::app::RenderChoices& choices)
{
    auto file = gv::app::ChooseSaveFile("Render Video", m_document.Title() + ".mp4", "mp4",
                                        m_settings.render.folder);

    if (!file)
        return;

    RememberRenderChoices(choices, file->parent_path());
    StartVideoRender(*file, choices);
}

void App::RememberRenderChoices(const gv::app::RenderChoices& choices,
                           const std::filesystem::path& folder)
{
    m_settings.render = gv::app::RememberRender(choices, folder);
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
    m_clips.Request(m_document.Get().timeline);
    m_clips.WaitUntilIdle();
    return gv::engine::TimelineEndSeconds(m_document.Get().timeline, m_clips.Lookup(), kPlaybackRate);
}

void App::StartVideoRender(const std::filesystem::path& file, const gv::app::RenderChoices& choices)
{
    if (m_renderJob)
        return;

    DecodedTimelineSeconds();
    const gv::engine::RenderSettings frames = RenderSettingsFor(choices);
    const gv::app::VideoFile video{
        .path = file,
        .codec = ToVideoCodec(choices.codec),
        .quality = ToVideoQuality(choices.quality),
    };

    m_player.Pause();
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext);

    std::string error;
    m_renderFile = file;
    m_renderJob = gv::app::VideoRenderJob::Start(
        video, frames,
        m_document.Get(), m_clips.Lookup(), error);

    if (!m_renderJob)
    {
        ReportVideoRender(error);
        return;
    }

    const std::string seconds = std::to_string(std::lround(frames.seconds));
    const std::string name = file.filename().string();
    AddMessage("Rendering " + seconds + " s of video to \"" + name + "\"…");
}

auto App::RenderSettingsFor(const gv::app::RenderChoices& choices) -> gv::engine::RenderSettings
{
    const auto [loopStart, loopEnd] = m_player.Loop();
    const gv::app::RenderSpan span = gv::app::ChosenRenderSpan(choices, loopStart, loopEnd);

    const int liveScene = m_engine.LiveScene();
    const bool aSceneIsLive = liveScene >= 0;
    const int firstScene = aSceneIsLive ? liveScene : std::max(0, m_selectedScene);

    gv::engine::RenderSettings frames;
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
    if (m_renderJob->RenderFor(kRenderSliceMs))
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
        gv::app::ChimeAndBounceDockIcon();
}

} // namespace gv::app

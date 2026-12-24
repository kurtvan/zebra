#pragma once

// File > Render Video…: one render in progress, from the show to an MP4 file. It joins the engine's offline render
// (engine::VideoRender) to the encoder (io::VideoWriter), with its own video sources that decode every frame exactly
// on the render's clock. The App owns it and gives it a slice of each frame; the live engine pauses meanwhile, and
// the render dialog shows its Progress() and can Cancel() it.

#include "app/RenderChoices.hpp"
#include "app/VideoManager.hpp"
#include "engine/VideoRender.hpp"
#include "io/VideoWriter.hpp"

#include <chrono>
#include <filesystem>
#include <memory>
#include <string>

namespace gv::app {

/// Where a render is saved and how it's compressed. Its size, frame rate and sample rate come
/// from the render's own settings, so the file and the frames can't disagree.
struct VideoFile
{
    std::filesystem::path path; //!< Replaced if it exists.
    io::VideoCodec codec{io::VideoCodec::H264};
    io::VideoQuality quality{io::VideoQuality::High};
    long long bitRate{0}; //!< Video bits per second; 0: from the quality.
    bool withSound{true}; //!< False: video only.
};

class VideoRenderJob
{
public:
    /// Opens `file` and starts rendering `frames` of the show into it, with the editor's GL
    /// context current. A factory, not a constructor, so a failed start returns null with `error`
    /// set instead of leaving a half-built job.
    static auto Start(const VideoFile& file,
                      const engine::RenderSettings& frames,
                      const model::Performance& performance,
                      model::ClipAudio audio,
                      std::string& error) -> std::unique_ptr<VideoRenderJob>;

    /// Renders frames for about `budgetMs`. False once the file is finished, or the render failed (see Error()).
    auto RenderFor(double budgetMs) -> bool;

    /// Stops the render and deletes the partial file.
    void Cancel();

    auto Progress() const -> RenderProgress;

    /// Why the video wasn't saved; empty if it was (or still may be).
    auto Error() const -> const std::string&
    {
        return m_error;
    }
    auto PreviewTexture() const -> GLuint
    {
        return m_render->PreviewTexture();
    }

private:
    VideoRenderJob() = default;
    /// Closes the file once every frame is in; after an error, deletes it.
    void FinishFile();

    /// The show's videos, played frame by frame against the render's clock.
    void OpenVideos(const engine::RenderSettings& frames, const model::Performance& performance);

    std::unique_ptr<io::VideoWriter> m_writer; //!< Outlives m_render, whose sinks write to it.
    std::unique_ptr<VideoManager> m_videos;    //!< Outlives m_render, whose lanes draw its textures.
    std::unique_ptr<engine::VideoRender> m_render;
    std::string m_error;
    std::chrono::steady_clock::time_point m_started{std::chrono::steady_clock::now()};
};

} // namespace gv::app

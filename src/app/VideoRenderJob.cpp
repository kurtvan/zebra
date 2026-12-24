// A render to an MP4 file in progress: the engine's frames and sound into the encoder (see VideoRenderJob.hpp).

#include "app/VideoRenderJob.hpp"

#include <chrono>

namespace gv::app {

namespace {

/// The file's encoding: its path, codec and quality, with the render's size, frame rate and
/// sample rate.
auto EncodingFor(const VideoFile& file, const engine::RenderSettings& frames) -> io::EncoderSettings
{
    return {
        .file = file.path,
        .width = frames.width,
        .height = frames.height,
        .fps = frames.fps,
        .codec = file.codec,
        .quality = file.quality,
        .sampleRate = frames.sampleRate,
        .bitRate = file.bitRate,
        .withSound = file.withSound,
    };
}

/// The offline render of the show, sending each finished frame and its sound to `writer`.
auto RenderInto(io::VideoWriter& writer,
                const engine::RenderSettings& frames,
                const model::Performance& performance,
                model::ClipAudio audio) -> std::unique_ptr<engine::VideoRender>
{
    auto writeFrame = [&writer](std::span<const std::uint8_t> bgra, long long frame) {
        return writer.AppendFrame(bgra, frame);
    };
    auto writeSound = [&writer](std::span<const float> stereo, int64_t first, bool last) {
        return writer.AppendAudio(stereo, first, last);
    };

    return std::make_unique<engine::VideoRender>(
        frames, performance, std::move(audio), writeFrame, writeSound);
}

} // namespace

auto VideoRenderJob::Start(const VideoFile& file,
                           const engine::RenderSettings& frames,
                           const model::Performance& performance,
                           model::ClipAudio audio,
                           std::string& error) -> std::unique_ptr<VideoRenderJob>
{
    auto job = std::unique_ptr<VideoRenderJob>(new VideoRenderJob());

    job->m_writer = io::VideoWriter::Open(EncodingFor(file, frames), error);
    if (!job->m_writer)
        return nullptr;

    job->m_render = RenderInto(*job->m_writer, frames, performance, std::move(audio));
    job->OpenVideos(frames, performance);

    const bool started = job->m_render->Start(job->m_videos.get());
    if (!started)
    {
        error = job->m_render->Error();
        job->m_writer->Cancel();
        return nullptr;
    }

    job->m_started = std::chrono::steady_clock::now(); // after the first scene loaded
    return job;
}

void VideoRenderJob::OpenVideos(const engine::RenderSettings& frames,
                                const model::Performance& performance)
{
    const engine::VideoRender* render = m_render.get();
    auto openStepped = [render](const std::filesystem::path& file) {
        return io::CreateSteppedVideoSource(file, [render] { return render->ClockSeconds(); });
    };

    m_videos = std::make_unique<VideoManager>(openStepped);
    m_videos->SetCanvasSize(frames.width, frames.height);
    m_videos->Load(performance);
}

auto VideoRenderJob::RenderFor(double budgetMs) -> bool
{
    const auto start = std::chrono::steady_clock::now();
    while (std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - start).count() < budgetMs)
    {
        if (!m_render->RenderNextFrame())
        {
            FinishFile();
            return false;
        }
    }
    return true;
}

void VideoRenderJob::Cancel()
{
    m_writer->Cancel();
}

auto VideoRenderJob::Progress() const -> RenderProgress
{
    const double elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - m_started).count();
    return {m_render->FramesRendered(), m_render->FrameCount(), elapsed};
}

void VideoRenderJob::FinishFile()
{
    if (m_render->Error().empty() && m_writer->Finish())
        return;
    m_error = !m_writer->Error().empty() ? m_writer->Error() : m_render->Error();
    m_writer->Cancel();
}

} // namespace gv::app

// A file video for renders: it plays against the render's stepped clock instead of the wall clock, and each
// Update() shows exactly the frame at the clock's time (VideoPlayhead says where, VideoFrameReader decodes it).
// It behaves like FileVideoSource.mm (start, speed, loop, pause, restart), so VideoManager drives either.

#include "io/VideoSource.hpp"

#include "common/log.hpp"
#include "io/VideoFrameReader.hpp"
#include "io/VideoPlayhead.hpp"
#include "io/macos/RectToTexture.hpp"

#include <algorithm>
#include <iterator>
#include <utility>

#import <CoreVideo/CoreVideo.h>
#import <OpenGL/OpenGL.h>

namespace gv::io {

namespace {

constexpr const char* kLogCategory = "video";

class SteppedVideoSource final : public VideoSource
{
public:
    SteppedVideoSource(const std::filesystem::path& file, std::function<double()> clockSeconds)
        : m_file(file)
        , m_clock(std::move(clockSeconds))
    {
        std::error_code ec;
        if (!std::filesystem::is_regular_file(file, ec))
        {
            m_state = VideoState::Missing;
            GV_LOG_WARN(kLogCategory, "video file not found: %s", file.c_str());
            return;
        }
        m_reader = VideoFrameReader::Open(file);
        if (!m_reader || !CreateTextureCache())
        {
            m_state = VideoState::Failed;
            m_reader.reset();
            GV_LOG_ERROR(kLogCategory, "can't decode %s for the render", file.c_str());
            return;
        }
        m_playhead.SetDuration(m_reader->DurationSeconds(), m_clock());
        const auto transform = m_reader->UprightTransform();
        std::copy(transform.begin(), transform.end(), std::begin(m_placement.transform));
    }

    ~SteppedVideoSource() override
    {
        m_reader.reset(); // its frames before the cache that made textures of them
        if (m_cache != nullptr)
            CFRelease(m_cache);
    }

    auto Update() -> GLuint override
    {
        if (!m_reader)
            return 0;
        const VideoFrameReader::Frame frame = m_reader->FrameAt(m_playhead.PositionAt(m_clock()));
        if (frame.pixels != nullptr && (frame.seconds != m_shownSeconds || !m_shown))
            ConvertFrame(frame);
        return m_converter.Current();
    }

    void SetActive(bool active) override
    {
        m_playhead.SetActive(active, m_clock());
    }

    void Restart() override
    {
        m_playhead.Restart(m_clock());
    }

    void SetPlayback(double startSeconds, double speed) override
    {
        if (!m_playbackSet || startSeconds != m_startSeconds)
            m_playhead.SetStart(startSeconds, m_clock());
        m_playbackSet = true;
        m_startSeconds = startSeconds;
        m_playhead.SetSpeed(speed, m_clock());
    }

    void SetLoop(bool loop) override
    {
        m_playhead.SetLoop(loop, m_clock());
    }

    void SetLayout(VideoFit fit, int canvasWidth, int canvasHeight) override
    {
        if (fit == m_placement.fit && canvasWidth == m_placement.width && canvasHeight == m_placement.height)
            return;
        m_placement.fit = fit;
        m_placement.width = canvasWidth;
        m_placement.height = canvasHeight;
        m_shown = false; // convert the frame again at the new size
    }

    auto DurationSeconds() const -> double override
    {
        return m_reader ? m_reader->DurationSeconds() : 0.0;
    }

    auto PositionSeconds() const -> double override
    {
        return m_playhead.PositionAt(m_clock());
    }

    auto State() const -> VideoState override
    {
        return m_state;
    }

    auto Describe() const -> std::string override
    {
        return m_file.filename().string();
    }

private:
    auto CreateTextureCache() -> bool
    {
        CGLContextObj context = CGLGetCurrentContext();
        return context != nullptr &&
               CVOpenGLTextureCacheCreate(kCFAllocatorDefault, nullptr, context, CGLGetPixelFormat(context), nullptr, &m_cache) == kCVReturnSuccess;
    }

    /// Turns the decoded frame into the upright, fitted texture the lanes blend.
    void ConvertFrame(const VideoFrameReader::Frame& frame)
    {
        CVOpenGLTextureRef texture = nullptr;
        if (CVOpenGLTextureCacheCreateTextureFromImage(kCFAllocatorDefault, m_cache, frame.pixels, nullptr, &texture) != kCVReturnSuccess)
        {
            if (m_state != VideoState::Failed)
                GV_LOG_ERROR(kLogCategory, "can't turn a frame of %s into a texture", m_file.c_str());
            m_state = VideoState::Failed;
            return;
        }
        const int width = static_cast<int>(CVPixelBufferGetWidth(frame.pixels));
        const int height = static_cast<int>(CVPixelBufferGetHeight(frame.pixels));
        m_converter.Convert(CVOpenGLTextureGetName(texture), width, height, CVOpenGLTextureIsFlipped(texture), m_placement);
        CFRelease(texture);
        CVOpenGLTextureCacheFlush(m_cache, 0);
        m_shownSeconds = frame.seconds;
        m_shown = true;
        m_state = VideoState::Live;
    }

    std::filesystem::path m_file;
    std::function<double()> m_clock;
    std::unique_ptr<VideoFrameReader> m_reader;
    VideoPlayhead m_playhead;
    double m_startSeconds{0.0};
    bool m_playbackSet{false};
    VideoState m_state{VideoState::Starting};
    CVOpenGLTextureCacheRef m_cache{nullptr};
    RectToTexture m_converter;
    RectToTexture::Placement m_placement;
    double m_shownSeconds{0.0}; //!< The converted frame's start.
    bool m_shown{false};        //!< A frame is converted, at the current placement.
};

} // namespace

auto CreateSteppedVideoSource(const std::filesystem::path& file, std::function<double()> clockSeconds) -> std::unique_ptr<VideoSource>
{
    return std::make_unique<SteppedVideoSource>(file, std::move(clockSeconds));
}

} // namespace gv::io

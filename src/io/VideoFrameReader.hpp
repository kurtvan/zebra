#pragma once

// Reads a video file's frames by time, exactly: the frame on screen at a given second, decoded with AVAssetReader.
// Renders use it (through the stepped file source, SteppedVideoSource.mm) so each rendered frame shows exactly
// the right video frame however long it took to draw. Live playback uses AVPlayer instead (FileVideoSource.mm).

#include <CoreVideo/CVPixelBuffer.h>

#include <array>
#include <filesystem>
#include <memory>

namespace gv::io {

class VideoFrameReader
{
public:
    /// A decoded frame: BGRA, IOSurface-backed (GL can use it without a copy). Owned by the reader.
    struct Frame
    {
        CVPixelBufferRef pixels{nullptr};
        double seconds{0.0}; //!< When it starts showing.
    };

    /// Opens `file`'s first video track; blocks while it reads the file's header. Null if it can't be read.
    static auto Open(const std::filesystem::path& file) -> std::unique_ptr<VideoFrameReader>;
    ~VideoFrameReader();

    VideoFrameReader(const VideoFrameReader&) = delete;
    auto operator=(const VideoFrameReader&) -> VideoFrameReader& = delete;

    /// The frame showing at `seconds`: the last one that starts at or before it (the first one before the
    /// video starts, the last one after it ends). Valid until the next call; no pixels if nothing decoded.
    /// Reading forward is cheap; going back, or far ahead, decodes again from the keyframe before `seconds`.
    auto FrameAt(double seconds) -> Frame;

    auto DurationSeconds() const -> double;

    /// Stored frame -> upright picture (a CGAffineTransform: a, b, c, d, tx, ty), as phones record it.
    auto UprightTransform() const -> std::array<double, 6>;

    struct Impl;

private:
    explicit VideoFrameReader(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

} // namespace gv::io

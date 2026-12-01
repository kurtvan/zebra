#pragma once

#include <cstdint>
#include <filesystem>
#include <memory>
#include <optional>
#include <vector>

namespace gv::io {

/// A video file's frames in order, for small previews: decoded on the CPU, turned upright and scaled to fill
/// width x height (cropping what doesn't fit), as bottom-up RGBA. Not tied to a thread or a GL context.
class VideoFrames
{
public:
    virtual ~VideoFrames() = default;

    /// The next frame into `rgba` (width x height x 4), and its time in seconds; nothing at the end.
    virtual auto Next(std::vector<std::uint8_t>& rgba) -> std::optional<double> = 0;

    /// The file's length in seconds, or 0 if it isn't known.
    virtual auto DurationSeconds() const -> double = 0;
};

/// Reads `file` from `startSeconds` on, or nothing if it can't be read (missing, or no video track).
auto OpenVideoFrames(const std::filesystem::path& file, double startSeconds, int width, int height) -> std::unique_ptr<VideoFrames>;

} // namespace gv::io

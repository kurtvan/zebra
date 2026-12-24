#pragma once

// Writes an MP4 file: H.264 or HEVC video (hardware encoded by VideoToolbox) and AAC stereo audio, through
// AVFoundation's AVAssetWriter. Video renders feed it frame by frame; it never drops a frame, it waits instead.

#include <cstdint>
#include <filesystem>
#include <memory>
#include <span>
#include <string>

namespace gv::io {

enum class VideoCodec
{
    H264,
    Hevc,
};

enum class VideoQuality
{
    Good,
    High,
    Best,
};

/// How a video file is encoded: where it goes, its size, frame rate, codec, quality and sound.
struct EncoderSettings
{
    std::filesystem::path file; //!< Replaced if it exists.
    int width{1920};            //!< Even.
    int height{1080};           //!< Even.
    int fps{30};
    VideoCodec codec{VideoCodec::H264};
    VideoQuality quality{VideoQuality::High};
    int sampleRate{48000}; //!< Of the audio handed to AppendAudio.
    long long bitRate{0};  //!< Video bits per second; 0: from the quality.
    bool withSound{true};  //!< False: video only; AppendAudio's sound is dropped.
};

/// Bits per second of video: the settings' own, or for `quality` at this size and frame rate.
auto VideoBitRate(const EncoderSettings& encoding) -> long long;

class VideoWriter
{
public:
    /// Opens `encoding.file` for writing. Null with `error` set (in plain words) if it can't.
    static auto Open(const EncoderSettings& encoding, std::string& error)
        -> std::unique_ptr<VideoWriter>;
    ~VideoWriter();

    VideoWriter(const VideoWriter&) = delete;
    auto operator=(const VideoWriter&) -> VideoWriter& = delete;

    /// Adds video frame `frame` (shown at frame / fps): BGRA bytes, rows top-down, `width * 4` bytes each.
    auto AppendFrame(std::span<const std::uint8_t> bgra, long long frame) -> bool;

    /// Adds interleaved stereo audio starting at audio frame `firstFrame` (at the settings' sample rate). `last`:
    /// the sound ends here, so the writer stops waiting for more of it before it writes the last frames.
    auto AppendAudio(std::span<const float> stereo, int64_t firstFrame, bool last) -> bool;

    /// Finishes the file and waits until it's written. False with Error() if it couldn't be.
    auto Finish() -> bool;

    /// Stops writing and deletes the partial file.
    void Cancel();

    /// What went wrong, in plain words; empty while it's fine.
    auto Error() const -> std::string;

    struct Impl;

private:
    explicit VideoWriter(std::unique_ptr<Impl> impl);
    std::unique_ptr<Impl> m_impl;
};

} // namespace gv::io

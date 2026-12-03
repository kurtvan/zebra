#pragma once

// Renders a show to video offline, frame by frame. It runs its own Engine on a stepped clock: each tick moves
// exactly one frame, hears exactly that frame's slice of the timeline and is waited for, so no frame is dropped
// or merged and the same show gives the same video every time. Frames and the timeline's mix go to sinks; the
// app's VideoRenderJob encodes them to MP4.

#include "engine/Engine.hpp"
#include "model/Performance.hpp"

#include <cstdint>
#include <functional>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace gv::engine {

struct RenderSettings
{
    int width{1920};
    int height{1080};
    int fps{30};
    double seconds{30.0};
    int sampleRate{48000};
    int scene{0};            //!< Shown from the start, until a cue says otherwise.
    unsigned shuffleSeed{1}; //!< Shuffled switchers pick the same inputs every render.
};

/// Frames in a video `seconds` long at `fps`: at least 1, rounded up.
auto VideoFrameCount(double seconds, int fps) -> long long;

/// The timeline frames (at `sampleRate`) that video frame `frame` lasts for. Consecutive spans touch exactly.
auto AudioSpanOfFrame(long long frame, int fps, int sampleRate) -> FrameSpan;

/// Where the timeline's last clip ends, in seconds (a clip whose audio isn't decoded counts as empty).
auto TimelineEndSeconds(const model::Timeline& timeline, const model::ClipAudio& audio, int sampleRate) -> double;

/// The scene to show at `seconds`: the one cued then, else `fallback` (no cue yet, or the cued scene is gone).
auto SceneAtSeconds(const model::Performance& performance, double seconds, int fallback) -> int;

class VideoRender
{
public:
    /// A frame: BGRA, rows top-down, `width * 4` bytes each. Returns false to stop the render.
    using FrameSink = std::function<bool(std::span<const std::uint8_t> bgra, long long frame)>;
    /// Sound: interleaved stereo from timeline frame `firstFrame`; `last` when the video's sound ends with it.
    using AudioSink = std::function<bool(std::span<const float> stereo, int64_t firstFrame, bool last)>;

    VideoRender(RenderSettings settings, model::Performance performance, model::ClipAudio audio, FrameSink frames, AudioSink sound);
    ~VideoRender();

    VideoRender(const VideoRender&) = delete;
    auto operator=(const VideoRender&) -> VideoRender& = delete;

    /// Starts the render's own engine and waits until its first scene is live. Call with the GL context current
    /// that every later call uses (the lanes share with it). `video` may be null. False: see Error().
    auto Start(VideoProvider* video, int lanes = 2) -> bool;

    /// Renders the next frame and hands it and its sound on. False once every frame is done, or on an error.
    auto RenderNextFrame() -> bool;

    auto FramesRendered() const -> long long
    {
        return m_frame;
    }
    auto FrameCount() const -> long long
    {
        return m_frameCount;
    }
    /// Why the render stopped early, in plain words; empty while it's fine.
    auto Error() const -> const std::string&
    {
        return m_error;
    }
    /// The newest rendered frame, for a preview.
    auto PreviewTexture() const -> GLuint
    {
        return m_engine ? m_engine->PresentedTexture() : 0;
    }

private:
    /// Goes to the scene the timeline cues at this frame's time, if it's another one.
    auto FollowCues() -> bool;
    /// Triggers scene `index` and waits, without ticking, until it's live.
    auto GoLiveAndWait(int index) -> bool;
    /// Waits until the frame of tick `tick` is presented. The lane gets no new tick meanwhile, so none merge.
    auto WaitForFrame(long long tick) -> bool;
    /// Reads the presented frame back and hands it on.
    auto SendFrame() -> bool;
    /// Hands on the sound (as heard) up to frame `frame`. It runs ahead of the picture: the encoder interleaves
    /// the two and may wait for sound.
    auto SendAudioUpTo(long long frame) -> bool;
    auto Fail(std::string message) -> bool;

    RenderSettings m_settings;
    model::Performance m_performance;
    model::ClipAudio m_audio;
    FrameSink m_frames;
    AudioSink m_sound;
    std::unique_ptr<Engine> m_engine;
    EngineClock m_clock{EngineClock::Stepped()};
    GLuint m_readFbo{0};
    std::vector<std::uint8_t> m_pixels;
    long long m_frameCount{0};
    long long m_frame{0};
    long long m_audioSent{0}; //!< Frames whose sound was handed on.
    int m_scene{-1};
    std::string m_error;
};

} // namespace gv::engine

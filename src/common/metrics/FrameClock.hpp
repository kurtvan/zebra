// The frame-time tick: each drawing thread (the editor window, each lane) ends every frame here.
// The one shared "frame done" hook, kept tiny so profilers can hang off it too. Metrics turn
// the ticks into fps and frame-time percentiles (Metrics.hpp, FrameStats.hpp).

#pragma once

#include <chrono>
#include <memory>
#include <string>

namespace gv::metrics {

struct FrameStream; // Metrics.cpp

/// Times one stream of frames, on one thread.
class FrameClock
{
public:
    explicit FrameClock(std::string name);
    ~FrameClock();

    FrameClock(const FrameClock&) = delete;
    auto operator=(const FrameClock&) -> FrameClock& = delete;

    /// A frame is done, `busyMs` of the time since the last one spent working (the rest waited
    /// for the display or for work).
    void EndFrame(double busyMs);

    /// The same, for a frame that reaches the screen at `shownAt` (a window paced on the
    /// display's refreshes): frame times then count whole refreshes, as the audience sees them.
    void EndFrameShownAt(double busyMs, std::chrono::steady_clock::time_point shownAt);

    /// Forgets the last frame, so a pause (fullscreen left, a lane no longer live) doesn't count
    /// as one long frame.
    void Pause();

private:
    std::shared_ptr<FrameStream> m_stream;
    std::chrono::steady_clock::time_point m_lastFrame{};
};

} // namespace gv::metrics

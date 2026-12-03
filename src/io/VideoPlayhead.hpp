#pragma once

// Where a file video is, in its own seconds, when it plays against a clock: a player's start point, speed, pause,
// loop and restart worked out as plain maths, with no decoding. Renders use it (SteppedVideoSource.mm), so a
// rendered video moves exactly as far each frame as the render's stepped clock does. Pure: tested without video.

namespace gv::io {

class VideoPlayhead
{
public:
    /// The video's length in seconds. 0 (not known): it never loops or ends.
    void SetDuration(double seconds, double now);

    /// Moves the start point (where it starts, restarts and loops back to) and jumps there.
    void SetStart(double seconds, double now);

    /// Plays this many times faster than the clock from `now` on, carrying on from where it is.
    void SetSpeed(double speed, double now);

    /// Plays (true) or pauses where it is.
    void SetActive(bool active, double now);

    /// Loops back to the start point at the end (true), or holds its last frame. Turning it back on while it
    /// holds jumps to the start point, as live playback does.
    void SetLoop(bool loop, double now);

    /// Jumps back to the start point.
    void Restart(double now);

    /// Where it is at clock time `now` (never earlier than the last call): looped back, or held at the end.
    auto PositionAt(double now) const -> double;

    /// Not looping, and played to its end.
    auto HasEnded(double now) const -> bool;

private:
    /// The start point it really uses: one past the end (when the length is known) plays from the beginning.
    auto StartPoint() const -> double;
    /// Moves the position up to `now`, so a change from now on doesn't rewrite the past.
    void CatchUpTo(double now);

    double m_duration{0.0};
    double m_start{0.0};
    double m_speed{1.0};
    double m_position{0.0}; //!< At clock time m_since.
    double m_since{0.0};
    bool m_active{false};
    bool m_loop{true};
};

} // namespace gv::io

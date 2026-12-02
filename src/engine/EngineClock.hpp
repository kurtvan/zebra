#pragma once

// The one clock everything that moves with time reads: LFOs and other signals, ISF TIME/TIMEDELTA, switcher
// intervals and the silence the audio nodes follow without input. Live, it follows the wall clock; for a render,
// it's stepped by exactly one frame at a time, so the same show gives the same frames every time.
//
// Usage: advance it once per tick, then pass it to Engine::Tick.
//   Live:    clock.Advance();             engine.Tick(clock, ...);
//   Render:  engine.Tick(clock, ...);     clock.Advance(1.0 / fps);   // frame 0 at 0 s, frame n at n / fps
// Pure: no GL, no threads.

#include <functional>

namespace gv::engine {

/// Times closer than this count as the same instant (a sum of float-ish seconds may land a hair early or late).
constexpr double kClockTolerance = 1e-9;

/// True once `length` seconds have passed from `start` to `now` (both engine clock seconds). A timed span
/// stepped at `fps` ends on its `length * fps`-th step exactly (rounded up when that isn't whole).
inline auto Reached(double now, double start, double length) -> bool
{
    return now - start >= length - kClockTolerance;
}

class EngineClock
{
public:
    /// Monotonic seconds; Live() uses std::chrono::steady_clock unless a test gives its own.
    using WallSource = std::function<double()>;

    /// 1/705,600,000 s ("flicks"): a whole number of them in a frame at 24, 25, 30, 48, 50, 60, 90, 100 and
    /// 120 fps and in a sample at 44.1 and 48 kHz, so stepped time never drifts.
    static constexpr long long kFlicksPerSecond = 705'600'000;

    /// Follows `wall` (default: the steady clock), counting from now.
    static auto Live(WallSource wall = {}) -> EngineClock;
    /// Starts at 0 s and moves only by Advance(dt).
    static auto Stepped() -> EngineClock;

    auto IsLive() const -> bool
    {
        return static_cast<bool>(m_wall);
    }

    /// Once per tick. Live: reads the wall clock (`dt` is ignored). Stepped: moves on by exactly `dt` seconds,
    /// rounded to a whole flick (a negative `dt` counts as 0).
    void Advance(double dt = 0.0);

    /// Seconds since the clock started.
    auto Seconds() const -> double;
    /// Seconds since the previous Advance (0 before the first).
    auto Delta() const -> double
    {
        return m_delta;
    }
    /// Advances so far: the tick index.
    auto Frame() const -> long long
    {
        return m_frame;
    }

private:
    EngineClock() = default;

    WallSource m_wall;      //!< Empty: stepped.
    double m_wallStart{0.0};
    double m_wallSeconds{0.0};
    long long m_flicks{0};  //!< Stepped time.
    double m_delta{0.0};
    long long m_frame{0};
};

/// ISF TIME and TIMEDELTA of a lane's live shaders, from engine clock seconds: TIME counts from when the live
/// instance went live (Restart), TIMEDELTA from the previous frame drawn (0 on the lane's very first one).
class ShaderTime
{
public:
    /// A new instance went live at `seconds`: TIME starts again from 0.
    void Restart(double seconds)
    {
        m_start = seconds;
        m_time = 0.0;
    }

    /// A frame is drawn at `seconds`.
    void Advance(double seconds)
    {
        const double now = seconds - m_start;
        m_delta = m_drawn ? now - m_time : 0.0;
        m_time = now;
        m_drawn = true;
    }

    auto Time() const -> double
    {
        return m_time;
    }
    auto Delta() const -> double
    {
        return m_delta;
    }

private:
    double m_start{0.0};
    double m_time{0.0};
    double m_delta{0.0};
    bool m_drawn{false};
};

} // namespace gv::engine

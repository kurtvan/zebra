// A video's position played against a clock, as plain maths (see VideoPlayhead.hpp).

#include "io/VideoPlayhead.hpp"

#include <algorithm>
#include <cmath>

namespace gv::io {

namespace {

/// Seconds. The time of a frame can add up to a hair less than it should: closer than this to the
/// end is the end, or a loop would show its last frame once more.
constexpr double kRounding = 1e-6;

} // namespace

void VideoPlayhead::SetDuration(double seconds, double now)
{
    CatchUpTo(now);
    m_duration = seconds;
}

void VideoPlayhead::SetStart(double seconds, double now)
{
    m_start = seconds;
    Restart(now);
}

void VideoPlayhead::SetSpeed(double speed, double now)
{
    CatchUpTo(now);
    m_speed = speed;
}

void VideoPlayhead::SetActive(bool active, double now)
{
    CatchUpTo(now);
    m_active = active;
}

void VideoPlayhead::SetLoop(bool loop, double now)
{
    const bool held = HasEnded(now);
    CatchUpTo(now);
    m_loop = loop;
    if (loop && held)
        Restart(now); // a held video starts looping again
}

void VideoPlayhead::Restart(double now)
{
    m_position = StartPoint();
    m_since = now;
}

auto VideoPlayhead::PositionAt(double now) const -> double
{
    const double position = m_position + (m_active ? (now - m_since) * m_speed : 0.0);
    const bool isBeforeEnd = m_duration <= 0.0 || position < m_duration - kRounding;

    if (isBeforeEnd)
        return position;

    if (!m_loop)
        return m_duration;

    const double start = StartPoint();
    const double length = m_duration - start;

    if (length <= 0.0)
        return start;

    return start + std::max(0.0, std::fmod(position - start + kRounding, length) - kRounding);
}

auto VideoPlayhead::HasEnded(double now) const -> bool
{
    return !m_loop && m_duration > 0.0 && PositionAt(now) >= m_duration;
}

auto VideoPlayhead::StartPoint() const -> double
{
    if (m_duration > 0.0 && m_start >= m_duration)
        return 0.0;
    return std::max(0.0, m_start);
}

void VideoPlayhead::CatchUpTo(double now)
{
    m_position = PositionAt(now);
    m_since = now;
}

} // namespace gv::io

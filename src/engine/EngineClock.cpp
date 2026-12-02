#include "engine/EngineClock.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>

namespace gv::engine {

auto EngineClock::Live(WallSource wall) -> EngineClock
{
    EngineClock clock;
    clock.m_wall = wall ? std::move(wall) : [] {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    };
    clock.m_wallStart = clock.m_wall();
    return clock;
}

auto EngineClock::Stepped() -> EngineClock
{
    return {};
}

void EngineClock::Advance(double dt)
{
    const double before = Seconds();
    if (IsLive())
        m_wallSeconds = m_wall() - m_wallStart;
    else
        m_flicks += std::llround(std::max(0.0, dt) * static_cast<double>(kFlicksPerSecond));
    m_delta = Seconds() - before;
    m_frame++;
}

auto EngineClock::Seconds() const -> double
{
    if (IsLive())
        return m_wallSeconds;
    return static_cast<double>(m_flicks) / static_cast<double>(kFlicksPerSecond);
}

} // namespace gv::engine

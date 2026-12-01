#include "engine/PresetClock.hpp"

#include <algorithm>

namespace gv::engine {

void PresetClock::Start(projectm_handle instance, double now)
{
    m_starts[instance] = now;
}

void PresetClock::Forget(projectm_handle instance)
{
    m_starts.erase(instance);
}

auto PresetClock::FrameTime(projectm_handle instance, double now) const -> double
{
    const auto it = m_starts.find(instance);
    if (it == m_starts.end())
        return -1.0;
    return std::max(0.0, now - it->second);
}

void RenderPresetFrame(projectm_handle instance, std::uint32_t fbo, double seconds)
{
    projectm_set_frame_time(instance, seconds);
    projectm_opengl_render_frame_fbo(instance, fbo);
}

} // namespace gv::engine

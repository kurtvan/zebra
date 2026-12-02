#pragma once

#include <projectM-4/projectM.h>

#include <cstdint>
#include <map>

namespace gv::engine {

/// Gives each projectM instance its frame time from one clock, instead of projectM reading the wall clock.
///
/// An instance's time is the clock's seconds since the instance was created: what projectM measured itself
/// before, so a live (wall) clock renders as it always did, and a stepped clock renders presets at the stepped
/// speed however long each frame takes to draw. Pure: no GL, no threads.
class PresetClock
{
public:
    /// `instance` was created at `now` (seconds on the clock).
    void Start(projectm_handle instance, double now);

    /// `instance` was destroyed.
    void Forget(projectm_handle instance);

    /// The frame time to render `instance` at `now`: seconds since its Start, never below 0. An instance
    /// that was never started gets -1, which leaves projectM on its own clock.
    auto FrameTime(projectm_handle instance, double now) const -> double;

private:
    std::map<projectm_handle, double> m_starts;
};

/// Renders one frame of `instance` into framebuffer `fbo` at `seconds` since it was created
/// (projectm_set_frame_time; a negative time uses projectM's own clock).
void RenderPresetFrame(projectm_handle instance, std::uint32_t fbo, double seconds);

} // namespace gv::engine

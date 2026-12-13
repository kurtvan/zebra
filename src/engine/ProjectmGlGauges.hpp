// The GL objects projectM holds (textures, framebuffers, programs), over every instance and
// thread, as metrics gauges: our own are counted by common/metrics/GlObjects.hpp, projectM's by
// our patch 0009. The App reads them once a frame, so they show in the perf line.

#pragma once

#include "common/metrics/Metrics.hpp"

#include <projectM-4/render_opengl.h>

#include <cstdint>

namespace gv::engine {

class ProjectmGlGauges
{
public:
    /// Reads projectM's live GL object counts into the gauges.
    void ReadCounts()
    {
        int64_t textures = 0;
        int64_t framebuffers = 0;
        int64_t programs = 0;
        projectm_get_gl_object_counts(&textures, &framebuffers, &programs);

        m_textures.Set(static_cast<double>(textures));
        m_framebuffers.Set(static_cast<double>(framebuffers));
        m_programs.Set(static_cast<double>(programs));
    }

private:
    metrics::Gauge m_textures{"projectm textures", metrics::GaugeKind::CacheSize};
    metrics::Gauge m_framebuffers{"projectm framebuffers", metrics::GaugeKind::CacheSize};
    metrics::Gauge m_programs{"projectm programs", metrics::GaugeKind::CacheSize};
};

} // namespace gv::engine

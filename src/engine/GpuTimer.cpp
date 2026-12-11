// Times frames on the GPU with GL_TIME_ELAPSED queries taken in turn, read late so the CPU never
// waits for the GPU.

#include "engine/GpuTimer.hpp"

#include "common/metrics/GlObjects.hpp"

namespace gv::engine {

void GpuTimer::Begin()
{
    if (m_queries[0] == 0)
        gl::GenQueries(kQueries, m_queries);

    m_timing = !m_pending[m_next];

    if (m_timing)
        glBeginQuery(GL_TIME_ELAPSED, m_queries[m_next]);
}

void GpuTimer::End()
{
    if (!m_timing)
        return;

    glEndQuery(GL_TIME_ELAPSED);
    m_pending[m_next] = true;
    m_next = (m_next + 1) % kQueries;
    m_timing = false;
}

auto GpuTimer::TakeFinishedMs() -> std::vector<double>
{
    std::vector<double> finished;

    for (int i = 0; i < kQueries; ++i)
    {
        if (!m_pending[i])
            continue;

        GLint available = 0;
        glGetQueryObjectiv(m_queries[i], GL_QUERY_RESULT_AVAILABLE, &available);

        if (!available)
            continue;

        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(m_queries[i], GL_QUERY_RESULT, &nanoseconds);
        m_pending[i] = false;
        finished.push_back(static_cast<double>(nanoseconds) / 1.0e6);
    }

    return finished;
}

void GpuTimer::Release()
{
    if (m_queries[0] != 0)
        gl::DeleteQueries(kQueries, m_queries);

    *this = {};
}

} // namespace gv::engine

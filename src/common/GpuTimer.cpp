// The GPU timer's query pool: queries are made on first use while recording, handed back once
// their result is read, and a zone is skipped rather than ever waiting for one.

#include "common/GpuTimer.hpp"

#include "common/metrics/GlObjects.hpp"

namespace gv::profiler {

namespace {

constexpr int kMaxQueries = 64; //!< About 8 frames of 8 zones in flight.

} // namespace

GpuTimer::GpuTimer(std::string trackName)
    : m_track(std::move(trackName))
{
}

void GpuTimer::SendResultsTo(ResultSink sink)
{
    m_sink = std::move(sink);
}

auto GpuTimer::Begin(const char* name, std::uint64_t tag) -> bool
{
    const bool wanted = m_sink != nullptr || IsRecording();

    if (m_open || !wanted)
        return false;

    const GLuint query = TakeQuery();
    if (query == 0)
        return false;

    m_pending.push_back({query, name, tag, NowNs()});
    m_open = true;
    glBeginQuery(GL_TIME_ELAPSED, query);
    return true;
}

void GpuTimer::End()
{
    if (!m_open)
        return;

    glEndQuery(GL_TIME_ELAPSED);
    m_open = false;
}

void GpuTimer::Collect()
{
    while (!m_pending.empty())
    {
        const bool frontIsOpen = m_open && m_pending.size() == 1;
        if (frontIsOpen || !TakeReadyResult(m_pending.front()))
            return;

        m_free.push_back(m_pending.front().query);
        m_pending.pop_front();
    }
}

void GpuTimer::Release()
{
    if (m_open)
        End();

    for (const Pending& pending : m_pending)
        m_free.push_back(pending.query);

    if (!m_free.empty())
        gl::DeleteQueries(static_cast<GLsizei>(m_free.size()), m_free.data());

    m_free.clear();
    m_pending.clear();
    m_queries = 0;
}

auto GpuTimer::TakeQuery() -> GLuint
{
    if (!m_free.empty())
    {
        const GLuint query = m_free.back();
        m_free.pop_back();
        return query;
    }

    if (m_queries >= kMaxQueries)
        return 0;

    GLuint query = 0;
    gl::GenQueries(1, &query);
    m_queries++;
    return query;
}

/// Records `pending` if its result is ready. Returns false if it isn't yet.
auto GpuTimer::TakeReadyResult(const Pending& pending) -> bool
{
    GLint available = 0;
    glGetQueryObjectiv(pending.query, GL_QUERY_RESULT_AVAILABLE, &available);

    if (available == 0)
        return false;

    GLuint64 nanoseconds = 0;
    glGetQueryObjectui64v(pending.query, GL_QUERY_RESULT, &nanoseconds);
    m_track.Record(pending.name, pending.sentNs, nanoseconds);

    if (m_sink)
        m_sink(pending.name, pending.tag, static_cast<double>(nanoseconds) / 1.0e6);

    return true;
}

} // namespace gv::profiler

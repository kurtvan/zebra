#pragma once

// Times the graphics card, a few frames behind so it never waits.

#include "graphview/Space.hpp"

#include <OpenGL/gl3.h>

#include <array>

namespace gv::prototype {

class CardTimer
{
public:
    CardTimer()
    {
        glGenQueries(static_cast<GLsizei>(m_queries.size()), m_queries.data());
    }

    void Begin()
    {
        glBeginQuery(GL_TIME_ELAPSED, m_queries[m_frame % m_queries.size()]);
    }

    void End()
    {
        glEndQuery(GL_TIME_ELAPSED);
        ++m_frame;
        if (m_frame < m_queries.size())
            return;

        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(m_queries[m_frame % m_queries.size()], GL_QUERY_RESULT, &nanoseconds);
        m_last = static_cast<float>(nanoseconds) * 1e-6f;
        m_steady = m_steady < 0.0f ? m_last : graphview::Mix(m_steady, m_last, 0.05f);
    }

    auto Last() const -> float
    {
        return m_last;
    }
    auto Steady() const -> float
    {
        return m_steady;
    }

private:
    std::array<GLuint, 4> m_queries{};
    std::size_t m_frame{0};
    float m_last{-1.0f}, m_steady{-1.0f};
};

} // namespace gv::prototype

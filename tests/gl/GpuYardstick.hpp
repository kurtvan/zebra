#pragma once

// Tells how fast the graphics chip runs at the moment, for tests with a limit in milliseconds: it
// slows down to save power, when it has little to do or the battery is low.

#include "gl/GlTestContext.hpp"

#include <algorithm>
#include <array>

namespace gv::test {

/// Times ten passes that never change: a picture with depth cleared, and brought down to half size.
class GpuYardstick
{
public:
    GpuYardstick()
    {
        glGenQueries(1, &m_query);
        glGenRenderbuffers(1, &m_depth);
        glBindRenderbuffer(GL_RENDERBUFFER, m_depth);
        glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, kWide, kTall);

        glGenFramebuffers(2, m_fbos.data());
        for (size_t i = 0; i < 2; ++i)
        {
            glBindFramebuffer(GL_FRAMEBUFFER, m_fbos[i]);
            glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D,
                                   m_pictures[i], 0);
        }

        glBindFramebuffer(GL_FRAMEBUFFER, m_fbos[0]);
        glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, m_depth);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }
    ~GpuYardstick()
    {
        glDeleteQueries(1, &m_query);
        glDeleteRenderbuffers(1, &m_depth);
        glDeleteFramebuffers(2, m_fbos.data());
        glDeleteTextures(2, m_pictures.data());
    }
    GpuYardstick(const GpuYardstick&) = delete;
    auto operator=(const GpuYardstick&) -> GpuYardstick& = delete;

    /// Draws the ten, and waits for their time.
    void Measure()
    {
        glBeginQuery(GL_TIME_ELAPSED, m_query);
        for (int pass = 0; pass < 10; ++pass)
            DrawPass();
        glEndQuery(GL_TIME_ELAPSED);
        glBindFramebuffer(GL_FRAMEBUFFER, 0);

        GLuint64 nanoseconds = 0;
        glGetQueryObjectui64v(m_query, GL_QUERY_RESULT, &nanoseconds);
        m_leastMs = std::min(m_leastMs, static_cast<double>(nanoseconds) / 1e6);
    }
    /// The least they took: the GPU has others' work in between.
    auto LeastMs() const -> double
    {
        return m_leastMs;
    }

private:
    static constexpr int kWide = 512, kTall = 288;

    void DrawPass() const
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbos[0]);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbos[1]);
        glBlitFramebuffer(0, 0, kWide, kTall, 0, 0, kWide / 2, kTall / 2, GL_COLOR_BUFFER_BIT,
                          GL_LINEAR);
    }

    GLuint m_query{0}, m_depth{0};
    std::array<GLuint, 2> m_fbos{};
    std::array<GLuint, 2> m_pictures{Texture(kWide, kTall, {}), Texture(kWide / 2, kTall / 2, {})};
    double m_leastMs{1e9};
};

} // namespace gv::test

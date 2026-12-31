#pragma once

// Tells how fast the graphics chip runs at the moment, for tests with a limit in milliseconds: it
// slows down to save power, and when other programs draw at the same time.

#include "gl/GlTestContext.hpp"

#include <algorithm>
#include <array>
#include <vector>

namespace gv::test {

/// How long the graphics chip takes over what `draw` draws. Waits for it.
template<typename DrawSomething>
auto GpuMillisecondsOf(const DrawSomething& draw) -> double
{
    GLuint query = 0;
    glGenQueries(1, &query);
    glFinish(); // what's drawn before it isn't counted
    glBeginQuery(GL_TIME_ELAPSED, query);
    draw();
    glEndQuery(GL_TIME_ELAPSED);

    GLuint64 nanoseconds = 0;
    glGetQueryObjectui64v(query, GL_QUERY_RESULT, &nanoseconds);
    glDeleteQueries(1, &query);
    return static_cast<double>(nanoseconds) / 1e6;
}

/// The middle one, which a few disturbed ones don't change.
inline auto MedianOf(std::vector<double> times) -> double
{
    const auto middle = times.begin() + static_cast<std::ptrdiff_t>(times.size() / 2);
    std::ranges::nth_element(times, middle);
    return *middle;
}

/// Ten drawings that never change, to time next to ten previews: like those, each fills a picture
/// with depth and brings it down to half its size.
class GpuYardstick
{
public:
    GpuYardstick()
    {
        AttachShader(GL_VERTEX_SHADER, R"(#version 410 core
            void main()
            {
                vec2 corner = vec2((gl_VertexID & 1) * 4 - 1, (gl_VertexID & 2) * 2 - 1);
                gl_Position = vec4(corner, 0.0, 1.0);
            })");
        AttachShader(GL_FRAGMENT_SHADER, R"(#version 410 core
            out vec4 colour;
            void main()
            {
                float value = gl_FragCoord.x * 0.001;
                for (int i = 0; i < 20; ++i)
                    value = sin(value * 1.7 + 0.3);
                colour = vec4(value);
            })");
        glLinkProgram(m_program);
        GLint isLinked = GL_FALSE;
        glGetProgramiv(m_program, GL_LINK_STATUS, &isLinked);
        REQUIRE(isLinked == GL_TRUE);

        glGenVertexArrays(1, &m_noVertices);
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
        glDeleteProgram(m_program);
        glDeleteVertexArrays(1, &m_noVertices);
        glDeleteRenderbuffers(1, &m_depth);
        glDeleteFramebuffers(2, m_fbos.data());
        glDeleteTextures(2, m_pictures.data());
    }
    GpuYardstick(const GpuYardstick&) = delete;
    auto operator=(const GpuYardstick&) -> GpuYardstick& = delete;

    void Draw() const
    {
        for (int pass = 0; pass < 10; ++pass)
            DrawPass();

        glBindFramebuffer(GL_FRAMEBUFFER, 0);
    }

private:
    static constexpr int kWide = 512, kTall = 288;

    void DrawPass() const
    {
        glBindFramebuffer(GL_FRAMEBUFFER, m_fbos[0]);
        glViewport(0, 0, kWide, kTall);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glUseProgram(m_program);
        glBindVertexArray(m_noVertices);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glUseProgram(0);

        glBindFramebuffer(GL_DRAW_FRAMEBUFFER, m_fbos[1]);
        glBlitFramebuffer(0, 0, kWide, kTall, 0, 0, kWide / 2, kTall / 2, GL_COLOR_BUFFER_BIT,
                          GL_LINEAR);
    }

    void AttachShader(GLenum type, const char* source) const
    {
        const GLuint shader = glCreateShader(type);
        glShaderSource(shader, 1, &source, nullptr);
        glCompileShader(shader);
        glAttachShader(m_program, shader);
        glDeleteShader(shader);
    }

    GLuint m_program{glCreateProgram()};
    GLuint m_noVertices{0}, m_depth{0};
    std::array<GLuint, 2> m_fbos{};
    std::array<GLuint, 2> m_pictures{Texture(kWide, kTall, {}), Texture(kWide / 2, kTall / 2, {})};
};

} // namespace gv::test

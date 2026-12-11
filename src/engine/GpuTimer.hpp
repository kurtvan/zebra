// Times frames on the GPU without ever stalling: a few GL_TIME_ELAPSED queries in turn, each
// result read a frame or two later once it has arrived. Used by each lane and the editor window.

#pragma once

#include <OpenGL/gl3.h>

#include <vector>

namespace gv::engine {

/// GPU time of frames drawn on one GL context. Use it only on that context's thread.
class GpuTimer
{
public:
    /// Starts timing a frame, unless every query is still waiting for its result.
    void Begin();
    void End();

    /// The GPU milliseconds of earlier frames whose results have arrived. Never waits.
    auto TakeFinishedMs() -> std::vector<double>;

    /// Deletes the queries. Call with the context that made them current.
    void Release();

private:
    static constexpr int kQueries = 3;

    GLuint m_queries[kQueries]{};
    bool m_pending[kQueries]{};
    int m_next{0};
    bool m_timing{false};
};

} // namespace gv::engine

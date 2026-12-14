// GPU zones on one GL context: a pool of GL_TIME_ELAPSED queries whose results are read a few
// frames later, never waited for, and recorded on the context's GpuTrack (Profiler.hpp). With a
// result sink (the always-on metrics), the zones are timed even while no trace records.

#pragma once

#include "common/Profiler.hpp"

#include <OpenGL/gl3.h>

#include <cstdint>
#include <deque>
#include <functional>
#include <string>
#include <vector>

namespace gv::profiler {

/// Times GL work on the context current on this thread. Make, use and Release it on that thread.
/// Zones don't nest: GL times one query at a time, so a zone begun inside another is skipped.
/// (Apple's GL has no GPU timestamps, so GL_TIME_ELAPSED is what there is.)
class GpuTimer
{
public:
    explicit GpuTimer(std::string trackName);

    /// Every zone's GPU milliseconds, as its result arrives, with the zone's name and the tag
    /// Begin was given (0 if none).
    using ResultSink =
        std::function<void(const char* name, std::uint64_t tag, double milliseconds)>;

    /// Times zones even while no trace records, and hands each result to `sink`.
    void SendResultsTo(ResultSink sink);

    /// Whether a zone begun now would be timed: a trace records, or a sink listens.
    auto Timing() const -> bool
    {
        return m_sink != nullptr || ActiveOutputs() != 0;
    }

    /// Starts timing `name`; `tag` comes back with its result (e.g. which node it timed).
    /// Returns false, and times nothing, when not Timing, when another zone is open, or when
    /// every query still waits for its result.
    auto Begin(const char* name, std::uint64_t tag = 0) -> bool;

    /// Ends the zone Begin started.
    void End();

    /// Records the zones whose results are ready, oldest first; never waits. Call once a frame.
    void Collect();

    /// Deletes the queries. Call with the context still current.
    void Release();

private:
    struct Pending
    {
        GLuint query{0};
        const char* name{nullptr};
        std::uint64_t tag{0};
        std::uint64_t sentNs{0};
    };

    auto TakeQuery() -> GLuint;
    auto TakeReadyResult(const Pending& pending) -> bool;

    GpuTrack m_track;
    ResultSink m_sink;
    std::vector<GLuint> m_free;
    std::deque<Pending> m_pending;
    int m_queries{0};
    bool m_open{false};
};

/// A GPU zone until the end of the scope: GV_GPU_ZONE(timer, "Editor: ImGui draw").
class GpuZone
{
public:
    GpuZone(GpuTimer* timer, const char* name, std::uint64_t tag = 0)
    {
        const bool timing = timer != nullptr && timer->Timing() && timer->Begin(name, tag);
        m_timer = timing ? timer : nullptr;
    }

    ~GpuZone()
    {
        if (m_timer != nullptr)
            m_timer->End();
    }

    GpuZone(const GpuZone&) = delete;
    auto operator=(const GpuZone&) -> GpuZone& = delete;

private:
    GpuTimer* m_timer{nullptr};
};

} // namespace gv::profiler

/// A GPU zone on `timer` (a GpuTimer*, may be null) until the end of the enclosing scope.
#define GV_GPU_ZONE(timer, name) \
    ::gv::profiler::GpuZone GV_PROFILER_JOIN(gvGpuZone, __LINE__)(timer, name)

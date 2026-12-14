// Measures what each node of a lane's live scene costs: on one live frame in kEveryFrames, each
// plan step is timed on its own (GPU, and the lane thread's CPU time) instead of the whole frame,
// since Apple's GL can't nest GPU timers. That frame lets the GPU finish each step before the next
// (else their times blur); results are read frames later, never waited for, into a NodeCostBook.

#pragma once

#include "common/GpuTimer.hpp"
#include "engine/NodeCosts.hpp"
#include "engine/ScenePool.hpp"

#include <mutex>
#include <string>
#include <vector>

namespace gv::engine {

/// The CPU time this thread has used, in ns: time spent waiting doesn't count.
auto ThreadCpuNs() -> std::uint64_t;

/// One lane's node costs. Measure on the lane's thread with its GL context current; read
/// Costs from any thread.
class NodeCostMeter
{
public:
    /// One live frame in this many measures its steps; the others time the whole frame.
    static constexpr long long kEveryFrames = 30;

    explicit NodeCostMeter(int lane);

    /// Before drawing a live frame of `live`: reads finished results, and returns whether this
    /// frame's steps are measured (then the frame itself must not be GPU timed).
    auto StartFrame(InstanceId live) -> bool;
    /// After the frame is drawn: no more steps are measured until the next StartFrame.
    void EndFrame();

    /// The live scene's node costs, costliest first.
    [[nodiscard]] auto Costs() const -> std::vector<NodeCost>;

    /// Deletes its GL queries. Call with the lane's context current.
    void Release();

    /// Times one step of the frame being measured until the end of its scope, as one GPU zone
    /// and the CPU time this thread spends (not the time it waits, e.g. for a busy GPU). Costs
    /// nothing when the meter is null or not measuring.
    class Step
    {
    public:
        /// A step of a picture's path (StepNodes).
        Step(NodeCostMeter* meter, const char* zone, const VideoStep& step);
        /// A step one node draws, e.g. a preset.
        Step(NodeCostMeter* meter, const char* zone, const std::string& node);
        ~Step();

        Step(const Step&) = delete;
        auto operator=(const Step&) -> Step& = delete;

    private:
        void Start(NodeCostMeter* meter, const char* zone, const std::vector<std::string>& nodes);

        NodeCostMeter* m_meter{nullptr};
        std::uint64_t m_tag{0};
        std::uint64_t m_startCpuNs{0};
    };

private:
    void AddGpuMs(std::uint64_t tag, double ms);
    [[nodiscard]] static auto Measures(const NodeCostMeter* meter) -> bool;

    profiler::GpuTimer m_timer;
    mutable std::mutex m_mutex; //!< Guards m_book: the editor reads it.
    NodeCostBook m_book;
    InstanceId m_instance{0};
    long long m_frames{0}; //!< Live frames started.
    bool m_measuring{false};
};

} // namespace gv::engine

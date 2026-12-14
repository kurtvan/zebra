// The lane's node cost measuring: which frames measure, and timing one step.

#include "engine/NodeCostMeter.hpp"

#include <time.h>

namespace gv::engine {

auto ThreadCpuNs() -> std::uint64_t
{
    return clock_gettime_nsec_np(CLOCK_THREAD_CPUTIME_ID);
}

NodeCostMeter::NodeCostMeter(int lane)
    : m_timer("GPU: Lane " + std::to_string(lane) + " nodes")
{
    m_timer.SendResultsTo([this](const char*, std::uint64_t tag, double ms) { AddGpuMs(tag, ms); });
}

auto NodeCostMeter::StartFrame(InstanceId live) -> bool
{
    m_timer.Collect();

    if (live != m_instance)
    {
        std::lock_guard<std::mutex> lock(m_mutex);
        m_book.Clear();
        m_instance = live;
    }

    m_measuring = m_frames++ % kEveryFrames == 0;

    // The first step starts on an idle GPU too (see ~Step).
    if (m_measuring)
        glFinish();

    return m_measuring;
}

void NodeCostMeter::EndFrame()
{
    m_measuring = false;
}

auto NodeCostMeter::Costs() const -> std::vector<NodeCost>
{
    std::lock_guard<std::mutex> lock(m_mutex);
    return m_book.Ranked();
}

void NodeCostMeter::Release()
{
    m_timer.Release();
}

void NodeCostMeter::AddGpuMs(std::uint64_t tag, double ms)
{
    std::lock_guard<std::mutex> lock(m_mutex);
    m_book.AddGpuMs(tag, ms);
}

auto NodeCostMeter::Measures(const NodeCostMeter* meter) -> bool
{
    return meter != nullptr && meter->m_measuring;
}

// Only a measured frame lists the step's nodes: the others cost one test.
NodeCostMeter::Step::Step(NodeCostMeter* meter, const char* zone, const VideoStep& step)
{
    if (Measures(meter))
        Start(meter, zone, StepNodes(step));
}

NodeCostMeter::Step::Step(NodeCostMeter* meter, const char* zone, const std::string& node)
{
    if (Measures(meter))
        Start(meter, zone, {node});
}

void NodeCostMeter::Step::Start(NodeCostMeter* meter,
                                const char* zone,
                                const std::vector<std::string>& nodes)
{
    if (nodes.empty() || nodes.front().empty())
        return;

    m_meter = meter;
    {
        std::lock_guard<std::mutex> lock(meter->m_mutex);
        m_tag = meter->m_book.TagOf(nodes);
    }

    meter->m_timer.Begin(zone, m_tag);
    m_startCpuNs = ThreadCpuNs();
}

NodeCostMeter::Step::~Step()
{
    if (m_meter == nullptr)
        return;

    const double cpuMs = static_cast<double>(ThreadCpuNs() - m_startCpuNs) / 1.0e6;

    // The GPU overlaps one pass's pixels with the next pass, so without this a heavy step's
    // time lands in the step after it.
    glFinish();
    m_meter->m_timer.End();

    std::lock_guard<std::mutex> lock(m_meter->m_mutex);
    m_meter->m_book.AddCpuMs(m_tag, cpuMs);
}

} // namespace gv::engine

// What each node of the live scene costs: the live lane's measurements (NodeCostMeter) plus its
// video's decoding and upload, for the canvas, the heavy-scene warning and the metrics.

#include "engine/Engine.hpp"

#include "common/metrics/Metrics.hpp"
#include "engine/EngineShared.hpp"
#include "engine/NodeCostMeter.hpp"
#include "model/nodes/NodeDef.hpp"

#include <cstdio>

namespace gv::engine {

namespace {

constexpr long long kTicksBetweenReports = 60; //!< About a second.
constexpr size_t kNodesReported = 5;
constexpr double kNewFrameWeight = 0.1; //!< As NodeCostBook's averages.

/// `node`'s label in `graph` ("Raymarch"), or its id if it's gone.
auto LabelOf(const model::Graph& graph, const std::string& node) -> std::string
{
    const model::Node* found = graph.Find(node);
    return found != nullptr ? model::Label(*found) : node;
}

} // namespace

auto Engine::NodeCosts(int index) const -> std::vector<NodeCost>
{
    const bool measured = HasScene(index) && index == m_pool.LiveScene() && m_liveLane >= 0;

    if (!measured)
        return {};

    auto costs = m_lanes[static_cast<size_t>(m_liveLane)]->NodeCosts();
    const bool showsVideo = m_liveVideoCost.node == m_liveProgram.sourceNode;

    if (showsVideo && !m_liveVideoCost.node.empty())
        AddNodeCost(costs, m_liveVideoCost);

    return costs;
}

void Engine::ReportCostliestNodes()
{
    if (m_tick % kTicksBetweenReports != 0)
        return;

    const int live = m_pool.LiveScene();
    std::vector<metrics::NodeCostReading> readings;

    for (const NodeCost& cost : NodeCosts(live))
    {
        if (readings.size() == kNodesReported)
            break;

        const auto& scene = m_performance.scenes[static_cast<size_t>(live)]; // live: it has costs
        const std::string name = scene.DisplayName() + ": " + LabelOf(scene.graph, cost.node);
        readings.push_back({name, cost.Ms()});
    }

    metrics::ReportCostliestNodes(std::move(readings));
}

auto Engine::CostliestLiveNode() const -> std::string
{
    const int live = m_pool.LiveScene();
    const auto costs = NodeCosts(live);

    if (costs.empty())
        return {};

    const auto& scene = m_performance.scenes[static_cast<size_t>(live)];
    char ms[32];
    std::snprintf(ms, sizeof(ms), " (%.1f ms)", costs.front().Ms());
    return LabelOf(scene.graph, costs.front().node) + ms;
}

auto Engine::TakeLiveVideoFrame(const model::VideoSource& source) -> VideoFrame
{
    const std::uint64_t startNs = ThreadCpuNs();
    const VideoFrame frame = m_videoProvider->FrameFor(source);
    const double ms = static_cast<double>(ThreadCpuNs() - startNs) / 1.0e6;

    if (m_liveVideoCost.node != m_liveProgram.sourceNode)
        m_liveVideoCost = {m_liveProgram.sourceNode, 0.0, ms};

    m_liveVideoCost.cpuMs += (ms - m_liveVideoCost.cpuMs) * kNewFrameWeight;
    return frame;
}

} // namespace gv::engine

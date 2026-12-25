// What each node of the live scene costs: the live lane's measurements (NodeCostMeter) plus its
// videos' decoding and upload, for the canvas, the heavy-scene warning and the metrics.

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

    for (const auto& [node, ms] : m_liveVideoMs)
        AddNodeCost(costs, {node, 0.0, ms});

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

auto Engine::TakeLiveVideoFrames() -> SceneVideoFrames
{
    SceneVideoFrames frames;
    std::map<std::string, double> costs;

    for (const ShownVideo& video : m_liveProgram.videos)
    {
        const std::uint64_t startNs = ThreadCpuNs();
        frames[video.node] = m_videoProvider->FrameFor(video.source);
        const double ms = static_cast<double>(ThreadCpuNs() - startNs) / 1.0e6;

        const auto before = m_liveVideoMs.find(video.node);
        const double average = before != m_liveVideoMs.end() ? before->second : ms;
        costs[video.node] = average + (ms - average) * kNewFrameWeight;
    }

    m_liveVideoMs = std::move(costs); // without those no longer on screen
    return frames;
}

} // namespace gv::engine

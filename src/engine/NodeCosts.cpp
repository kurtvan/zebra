// Attributing plan steps to nodes, and averaging their costs per node.

#include "engine/NodeCosts.hpp"

#include <algorithm>
#include <map>

namespace gv::engine {

namespace {

/// How much each new measured frame moves a step's average: about the last four count.
constexpr double kNewFrameWeight = 0.25;

void Average(double& average, bool& measured, double ms)
{
    average = measured ? average + (ms - average) * kNewFrameWeight : ms;
    measured = true;
}

void SortCostliestFirst(std::vector<NodeCost>& costs)
{
    std::stable_sort(costs.begin(), costs.end(),
                     [](const NodeCost& a, const NodeCost& b) { return a.Ms() > b.Ms(); });
}

} // namespace

auto StepNodes(const VideoStep& step) -> std::vector<std::string>
{
    if (step.isf)
        return {step.isf->node};

    if (step.blend)
        return {step.blend->node};

    if (step.camera)
        return {step.camera->node};

    if (step.field)
        return {step.field->node};

    if (step.image)
        return {step.image->node};

    if (step.text)
        return {step.text->node};

    if (step.place)
        return {step.place->node};

    if (step.feedback)
        return {step.feedback->node};

    if (step.push)
        return {step.push->node};

    return step.effectNodes;
}

void AddNodeCost(std::vector<NodeCost>& ranked, const NodeCost& extra)
{
    const auto found = std::find_if(ranked.begin(), ranked.end(),
                                    [&](const NodeCost& cost) { return cost.node == extra.node; });

    if (found == ranked.end())
    {
        ranked.push_back(extra);
    }
    else
    {
        found->gpuMs += extra.gpuMs;
        found->cpuMs += extra.cpuMs;
    }

    SortCostliestFirst(ranked);
}

auto NodeCostBook::TagOf(const std::vector<std::string>& nodes) -> std::uint64_t
{
    const auto known = std::find_if(m_steps.begin(), m_steps.end(),
                                    [&](const Step& step) { return step.nodes == nodes; });
    const auto index = static_cast<std::uint64_t>(known - m_steps.begin());

    if (known == m_steps.end())
        m_steps.push_back({nodes});

    return (static_cast<std::uint64_t>(m_generation) << 32) | (index + 1);
}

void NodeCostBook::AddGpuMs(std::uint64_t tag, double ms)
{
    Step* step = StepOf(tag);

    if (step != nullptr)
        Average(step->gpuMs, step->gpuMeasured, ms);
}

void NodeCostBook::AddCpuMs(std::uint64_t tag, double ms)
{
    Step* step = StepOf(tag);

    if (step != nullptr)
        Average(step->cpuMs, step->cpuMeasured, ms);
}

void NodeCostBook::Clear()
{
    m_steps.clear();
    m_generation++;
}

auto NodeCostBook::Ranked() const -> std::vector<NodeCost>
{
    std::map<std::string, NodeCost> byNode;

    for (const Step& step : m_steps)
    {
        const double share = 1.0 / static_cast<double>(std::max<size_t>(step.nodes.size(), 1));

        for (const std::string& node : step.nodes)
        {
            NodeCost& cost = byNode[node];
            cost.node = node;
            cost.gpuMs += step.gpuMs * share;
            cost.cpuMs += step.cpuMs * share;
        }
    }

    std::vector<NodeCost> ranked;

    for (auto& [node, cost] : byNode)
        ranked.push_back(std::move(cost));

    SortCostliestFirst(ranked);
    return ranked;
}

auto NodeCostBook::StepOf(std::uint64_t tag) -> Step*
{
    const auto generation = static_cast<std::uint32_t>(tag >> 32);
    const auto index = static_cast<size_t>(tag & 0xffffffffu);
    const bool current = generation == m_generation && index >= 1 && index <= m_steps.size();

    if (!current)
        return nullptr;

    return &m_steps[index - 1];
}

} // namespace gv::engine

// What each node of the live scene costs a frame: which nodes a drawn plan step stands for
// (StepNodes), and NodeCostBook, which folds each step's GPU and CPU times into per-node
// averages, costliest first. Pure; the lane's NodeCostMeter feeds it.

#pragma once

#include "engine/RenderPlan.hpp"

#include <cstdint>
#include <string>
#include <vector>

namespace gv::engine {

/// One node's average cost a frame.
struct NodeCost {
    std::string node; //!< Its id in the scene's graph.
    double gpuMs{0.0};
    double cpuMs{0.0};

    /// What it holds the frame up by: GPU and CPU work overlap, so the larger of the two.
    [[nodiscard]] auto Ms() const -> double
    {
        return gpuMs > cpuMs ? gpuMs : cpuMs;
    }
};

/// The nodes one drawn step stands for: its ISF shader, Camera or field node, or every effect
/// its one pass runs. None for the plain pass that only copies the picture.
auto StepNodes(const VideoStep& step) -> std::vector<std::string>;

/// Adds `extra` (e.g. a video's CPU upload time) to its node in `ranked`, keeping the ranking.
void AddNodeCost(std::vector<NodeCost>& ranked, const NodeCost& extra);

/// The measured steps of one scene, and what their nodes cost. A step shared by several nodes
/// (the effects of one pass) splits its time evenly between them.
class NodeCostBook
{
public:
    /// A non-zero number naming the step of `nodes`, to tag its GPU zone with. The same nodes
    /// get the same tag until Clear.
    auto TagOf(const std::vector<std::string>& nodes) -> std::uint64_t;

    /// Adds one frame's measurement of the step `tag` names. Tags from before a Clear are
    /// ignored, since their results arrive frames late.
    void AddGpuMs(std::uint64_t tag, double ms);
    void AddCpuMs(std::uint64_t tag, double ms);

    /// Forgets every step: another scene is being measured.
    void Clear();

    /// Each measured node's cost, costliest first.
    [[nodiscard]] auto Ranked() const -> std::vector<NodeCost>;

private:
    struct Step {
        std::vector<std::string> nodes;
        double gpuMs{0.0};
        double cpuMs{0.0};
        bool gpuMeasured{false};
        bool cpuMeasured{false};
    };

    /// The step `tag` names, or null if it's from before a Clear.
    auto StepOf(std::uint64_t tag) -> Step*;

    std::vector<Step> m_steps;
    std::uint32_t m_generation{1}; //!< Counts Clears; a tag's high half.
};

} // namespace gv::engine

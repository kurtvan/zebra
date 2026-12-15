// Counts each tempo-following LFO's beats: by the tempo over time, or on the Beat phase wired in.

#include "engine/LfoBeatCounter.hpp"

#include "model/nodes/LfoNode.hpp"

#include <cmath>

namespace gv::engine {

namespace {

/// `beats` counted round 0..kLfoCountedBeats.
auto WrapCount(double beats) -> double
{
    return beats - model::kLfoCountedBeats * std::floor(beats / model::kLfoCountedBeats);
}

/// The count `before` moved on `seconds` by the LFO's tempo, or put on its Beat phase.
auto CountOn(double before, const model::LfoParams& params, double seconds) -> double
{
    if (model::LfoFollowsBeatPhase(params))
        return WrapCount(model::LfoBeatsOnPhase(before, params.beatPhase));

    const double beatsPerSecond = model::BpmFromBeatTempo(params.tempo) / 60.0;
    return WrapCount(before + seconds * beatsPerSecond);
}

} // namespace

void LfoBeatCounter::Advance(const model::Graph& graph,
                             const model::SignalValues& signals,
                             double seconds)
{
    std::map<std::string, double> counted;

    for (const auto& node : graph.nodes)
    {
        const bool isLfo = std::holds_alternative<model::LfoParams>(node.params);

        if (!isLfo)
            continue;

        const model::Node moved = model::ModulatedNode(graph, node, signals);
        const auto& params = model::ParamsOf<model::LfoParams>(moved);

        if (!model::LfoFollowsTempo(params))
            continue;

        counted[node.id] = CountOn(m_beats[node.id], params, seconds);
    }

    m_beats = std::move(counted);
}

void LfoBeatCounter::AddLevelsTo(std::map<std::string, float>& levels) const
{
    for (const auto& [id, beats] : m_beats)
        levels[model::SignalKey(id, model::kLfoCountedBeatsLevel)] = static_cast<float>(beats);
}

} // namespace gv::engine

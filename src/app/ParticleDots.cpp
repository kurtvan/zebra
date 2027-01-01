// Planning the copies of live dots that previews show (ParticleDots.hpp).

#include "app/ParticleDots.hpp"

#include "engine/Engine.hpp"
#include "thumbnails/PreviewTriggers.hpp"

namespace gv::app {

namespace {

/// The copies take turns by count, each costing the schedule's flat first guess.
constexpr double kBudgetMs =
    ParticleDots::kMostCopiesPerFrame * thumbnails::PreviewSchedule::kFirstCostMs;

} // namespace

auto ParticleDots::Take(const PreviewFrame& frame, const NeededNodes& needed) -> scene3d::DotsByNode
{
    const std::vector<std::string> turns = TakeTurns(frame, needed);
    if (frame.engine == nullptr || needed.empty())
        return {};

    frame.engine->AskForParticleDots(frame.scene, turns);

    scene3d::DotsByNode dots;
    for (const auto& [node, isHovered] : needed)
    {
        const scene3d::DotsCopy copy = frame.engine->LastParticleDots(frame.scene, node);
        if (copy != nullptr && copy->count > 0)
            dots[node] = copy;
    }
    return dots;
}

auto ParticleDots::TakeTurns(const PreviewFrame& frame, const NeededNodes& needed)
    -> std::vector<std::string>
{
    // Another scene's nodes may have the same ids: they start afresh.
    if (frame.sceneId != m_sceneId)
        m_schedule.SetWanted({}, frame.now);

    m_sceneId = frame.sceneId;

    std::vector<thumbnails::PreviewWant> wants;
    for (const auto& [node, isHovered] : needed)
        wants.push_back({node, thumbnails::PreviewModeFor(isHovered), kRefreshSeconds});

    m_schedule.SetWanted(wants, frame.now);
    return m_schedule.TakeTurns(frame.now, kBudgetMs);
}

} // namespace gv::app

// The canvas's previews of picture nodes (ChainPreviews.hpp): which nodes have one, and whose turn
// it is to be copied out of the live frame.

#include "app/ChainPreviews.hpp"

#include "engine/Engine.hpp"
#include "thumbnails/PreviewTriggers.hpp"

namespace gv::app {

namespace {

/// The copies take turns by count: each costs the schedule's flat first guess, as the lane times
/// its frame whole and not each copy.
constexpr double kBudgetMs =
    ChainPreviews::kMostCopiesPerFrame * thumbnails::PreviewSchedule::kFirstCostMs;

} // namespace

void ChainPreviews::Plan(const PreviewFrame& frame, const engine::Engine* engine, int scene)
{
    m_engine = engine;
    m_scene = scene;

    if (engine == nullptr || frame.graph == nullptr)
        return;

    engine->ShowFinishedNodePictures();
    auto sources = frame.on ? engine->LivePictureSources(scene) : engine::PictureSources{};
    engine->AskForNodePictures(scene, TakeTurns(frame, std::move(sources)));
}

auto ChainPreviews::TakeTurns(const PreviewFrame& frame, engine::PictureSources sources)
    -> std::vector<engine::PictureAsk>
{
    m_on = frame.on;
    m_sources = std::move(sources);

    // Another scene's nodes may have the same ids: they start afresh.
    if (frame.sceneId != m_sceneId)
        m_schedule.SetWanted({}, frame.now);

    m_sceneId = frame.sceneId;
    m_schedule.SetWanted(WantedPreviews(frame), frame.now);

    std::vector<engine::PictureAsk> asks;

    for (const std::string& node : m_schedule.TakeTurns(frame.now, kBudgetMs))
        asks.push_back({node, m_sources.at(node)});

    return asks;
}

auto ChainPreviews::WantedPreviews(const PreviewFrame& frame) const
    -> std::vector<thumbnails::PreviewWant>
{
    std::vector<thumbnails::PreviewWant> wants;

    for (const model::Node& node : frame.graph->nodes)
    {
        const bool wanted = Shows(node) && node.expanded && IsDrawnNow(node.id);

        if (!wanted)
            continue;

        const auto mode = thumbnails::PreviewModeFor(node.id == frame.hovered);
        wants.push_back({node.id, mode, kRefreshSeconds});
    }

    return wants;
}

auto ChainPreviews::Shows(const model::Node& node) const -> bool
{
    return m_on && node.preview && thumbnails::HasPicturePreview(node);
}

auto ChainPreviews::IsDrawnNow(const std::string& node) const -> bool
{
    return m_sources.contains(node);
}

auto ChainPreviews::PictureOf(const std::string& node) const -> engine::NodePicture
{
    return m_engine != nullptr ? m_engine->LastNodePicture(m_scene, node) : engine::NodePicture{};
}

} // namespace gv::app

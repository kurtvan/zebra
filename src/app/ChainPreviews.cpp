// The canvas's previews of picture nodes (ChainPreviews.hpp): which nodes have one, and whose turn
// it is to be copied out of the live frame.

#include "app/ChainPreviews.hpp"

#include "engine/Engine.hpp"
#include "model/Groups.hpp"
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

    if (!m_on)
        return {};

    sources = CanvasSources(*frame.graph, std::move(sources));

    // Another scene's nodes may have the same ids: they start afresh.
    if (frame.sceneId != m_sceneId)
        m_schedule.SetWanted({}, frame.now);

    m_sceneId = frame.sceneId;
    MarkChanged(frame, sources);
    m_sources = std::move(sources);
    AskAgainForLoadingPresets(frame);
    m_schedule.SetWanted(WantedPreviews(frame), frame.now);

    std::vector<engine::PictureAsk> asks;

    for (const std::string& node : m_schedule.TakeTurns(frame.now, kBudgetMs))
        asks.push_back({node, m_sources.at(node)});

    return asks;
}

auto ChainPreviews::CanvasSources(const model::Graph& graph, engine::PictureSources sources)
    -> engine::PictureSources
{
    for (const model::Node& node : graph.nodes)
    {
        const int output = thumbnails::PicturedOutput(node);
        const bool showsInner = node.type == model::NodeType::Group && output >= 0;
        const auto inner = showsInner ? model::FlatOutput(graph, node.id, output) : std::nullopt;

        if (!inner)
            continue;

        const auto source = sources.find(inner->first);

        if (source != sources.end())
            sources[node.id] = source->second;
    }

    return sources;
}

void ChainPreviews::MarkChanged(const PreviewFrame& frame, const engine::PictureSources& sources)
{
    if (*frame.graph != m_lastGraph)
    {
        for (const std::string& node : thumbnails::NodesAfterEdit(m_lastGraph, *frame.graph))
            m_schedule.MarkEdited(node, frame.now);

        m_lastGraph = *frame.graph;
    }

    for (const auto& [node, source] : sources)
    {
        const auto before = m_sources.find(node);
        const bool switched = before != m_sources.end() && before->second != source;

        if (switched)
            m_schedule.MarkEdited(node, frame.now);
    }

    const auto moved = thumbnails::NodesMovedBySignals(*frame.graph, m_lastSignals, frame.signals);

    for (const std::string& node : moved)
        m_schedule.MarkMoved(node, frame.now);

    m_lastSignals = frame.signals;
}

void ChainPreviews::AskAgainForLoadingPresets(const PreviewFrame& frame)
{
    for (const model::Node& node : frame.graph->nodes)
    {
        const bool isDrawnPreset =
            node.type == model::NodeType::MilkdropPreset && IsDrawnNow(node.id);

        if (!isDrawnPreset)
            continue;

        const auto& file = model::ParamsOf<model::MilkdropPresetParams>(node).path;

        if (PictureOf(node.id).file != file.string())
            m_schedule.MarkMoved(node.id, frame.now);
    }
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

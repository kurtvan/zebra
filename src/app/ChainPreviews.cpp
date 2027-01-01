// The canvas's previews of picture nodes (ChainPreviews.hpp): which nodes have one, and whose turn
// it is to be copied out of the live frame.

#include "app/ChainPreviews.hpp"

#include "engine/Engine.hpp"
#include "model/Groups.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <utility>

namespace gv::app {

namespace {

/// The copies take turns by count: each costs the schedule's flat first guess, as the lane times
/// its frame whole and not each copy.
constexpr double kBudgetMs =
    ChainPreviews::kMostCopiesPerFrame * thumbnails::PreviewSchedule::kFirstCostMs;

/// For each group with a picture output, the node inside it that its pin stands for, by the ids the
/// engine plays them under.
auto NodesGroupsShow(const model::Graph& graph) -> std::map<std::string, std::string>
{
    if (!model::HasGroups(graph))
        return {};

    const model::FlatGraph flat = model::FlattenGroups(graph);
    std::map<std::string, std::string> shown;

    for (const model::Node& node : graph.nodes)
    {
        const int output = thumbnails::PicturedOutput(node);
        const bool isPictureGroup = node.type == model::NodeType::Group && output >= 0;

        if (!isPictureGroup)
            continue;

        const auto inner = flat.outputs.find(model::SignalKey(node.id, output));

        if (inner != flat.outputs.end())
            shown[node.id] = inner->second.first;
    }

    return shown;
}

} // namespace

void ChainPreviews::Plan(const PreviewFrame& frame,
                         const engine::Engine* engine,
                         int scene,
                         const NeededNodes& needed)
{
    m_engine = engine;
    m_scene = scene;

    if (engine == nullptr || frame.graph == nullptr)
        return;

    engine->ShowFinishedNodePictures();
    auto sources = frame.on ? engine->LivePictureSources(scene) : engine::PictureSources{};
    engine->AskForNodePictures(scene, TakeTurns(frame, std::move(sources), needed));
}

auto ChainPreviews::TakeTurns(const PreviewFrame& frame,
                              engine::PictureSources sources,
                              const NeededNodes& needed) -> std::vector<engine::PictureAsk>
{
    m_on = frame.on;

    if (!m_on)
        return {};

    // Another scene's nodes may have the same ids: they start afresh.
    if (frame.sceneId != m_sceneId)
        m_schedule.SetWanted({}, frame.now);

    m_sceneId = frame.sceneId;
    MarkEdits(frame);
    sources = WithGroups(std::move(sources));
    MarkMovedOn(frame, sources);
    MarkMixing(frame, sources);
    MarkOldFadePictures(sources);
    m_sources = std::move(sources);
    AskAgainForLoadingPresets(frame);

    std::vector<thumbnails::PreviewWant> wants = WantedPreviews(frame);
    AddNeeded(needed, wants);
    m_schedule.SetWanted(wants, frame.now);

    std::vector<engine::PictureAsk> asks;

    for (const std::string& node : m_schedule.TakeTurns(frame.now, kBudgetMs))
        asks.push_back({node, m_sources.at(node)});

    return asks;
}

void ChainPreviews::MarkEdits(const PreviewFrame& frame)
{
    if (*frame.graph == m_lastGraph)
        return;

    for (const std::string& node : thumbnails::NodesAfterEdit(m_lastGraph, *frame.graph))
        m_schedule.MarkEdited(node, frame.now);

    m_groupNodes = NodesGroupsShow(*frame.graph);
    m_lastGraph = *frame.graph;
}

auto ChainPreviews::WithGroups(engine::PictureSources sources) const -> engine::PictureSources
{
    for (const auto& [group, inner] : m_groupNodes)
    {
        const auto source = sources.find(inner);

        if (source != sources.end())
            sources[group] = source->second;

        const auto outgoing = sources.find(engine::FadingFrom(inner));

        if (outgoing != sources.end())
            sources[engine::FadingFrom(group)] = outgoing->second;
    }

    return sources;
}

void ChainPreviews::MarkMovedOn(const PreviewFrame& frame, const engine::PictureSources& sources)
{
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

void ChainPreviews::MarkMixing(const PreviewFrame& frame, const engine::PictureSources& sources)
{
    std::set<std::string> mixing;

    for (const model::Node& node : frame.graph->nodes)
    {
        const auto source = sources.find(node.id);
        const bool drawsItself = source != sources.end() && source->second == node.id;

        if (node.type == model::NodeType::Switcher && drawsItself)
            mixing.insert(node.id);
    }

    // Once more after the end, for the picture without the old one.
    std::set<std::string> moved = std::exchange(m_mixing, mixing);
    moved.merge(mixing);

    for (const std::string& node : thumbnails::WithDownstream(*frame.graph, std::move(moved)))
        m_schedule.MarkMoved(node, frame.now);
}

void ChainPreviews::MarkOldFadePictures(const engine::PictureSources& sources)
{
    // Once a newer picture is there, the old one's texture may be used for a newer one still.
    std::erase_if(m_oldFadePictures, [&](const auto& old) {
        const auto& [outgoing, texture] = old;
        return PictureOf(outgoing).texture != texture;
    });

    for (const auto& [node, source] : sources)
    {
        const std::string outgoing = engine::FadingFrom(node);
        const bool fadeStarts = sources.contains(outgoing) && !IsDrawnNow(outgoing);

        if (fadeStarts)
            m_oldFadePictures[outgoing] = PictureOf(outgoing).texture;
    }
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
        const bool isShown = Shows(node) && node.expanded && frame.CanSee(node.id);
        const bool wanted = isShown && IsDrawnNow(node.id);

        if (!wanted)
            continue;

        const auto mode = thumbnails::PreviewModeFor(node.id == frame.hovered);
        wants.push_back({node.id, mode, kRefreshSeconds});

        const std::string outgoing = engine::FadingFrom(node.id);

        if (IsDrawnNow(outgoing))
            wants.push_back({outgoing, mode, kRefreshSeconds});
    }

    return wants;
}

void ChainPreviews::AddNeeded(const NeededNodes& needed,
                              std::vector<thumbnails::PreviewWant>& wants) const
{
    for (const auto& [node, isHovered] : needed)
    {
        if (!IsDrawnNow(node))
            continue;

        const auto mode = thumbnails::PreviewModeFor(isHovered);
        const auto shown = std::ranges::find(wants, node, &thumbnails::PreviewWant::key);
        if (shown == wants.end())
            wants.push_back({node, mode, kRefreshSeconds});
        else if (isHovered)
            shown->mode = mode;
    }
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

auto ChainPreviews::FadingFromPictureOf(const std::string& node) const -> engine::NodePicture
{
    const std::string outgoing = engine::FadingFrom(node);

    if (!IsDrawnNow(outgoing))
        return {};

    const engine::NodePicture picture = PictureOf(outgoing);
    const auto old = m_oldFadePictures.find(outgoing);
    const bool isOld = old != m_oldFadePictures.end() && old->second == picture.texture;

    return isOld ? engine::NodePicture{} : picture;
}

auto ChainPreviews::FadeMix() const -> float
{
    return m_engine != nullptr ? m_engine->PresetFadeMix() : 1.f;
}

} // namespace gv::app

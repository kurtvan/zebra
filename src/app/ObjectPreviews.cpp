// The canvas's previews of 3D object nodes (ObjectPreviews.hpp).

#include "app/ObjectPreviews.hpp"

#include "model/Groups.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <algorithm>
#include <set>
#include <utility>

namespace gv::app {

namespace {

/// The Particles nodes whose dots a preview of `node` shows.
auto ParticlesShownBy(const model::Graph& flat, const std::string& node) -> std::vector<std::string>
{
    std::vector<std::string> particles;
    const bool isOnSphere = flat.Find(node)->type == model::NodeType::Material;
    if (isOnSphere)
        return particles;

    for (const model::Node& each : thumbnails::PartForObjectPreview(flat, node).nodes)
    {
        if (each.type == model::NodeType::Particles)
            particles.push_back(each.id);
    }
    return particles;
}

/// What `all` has, by node, of `nodes`.
template<typename ByNode>
auto ThoseOf(const std::vector<std::string>& nodes, const ByNode& all) -> ByNode
{
    ByNode those;
    for (const std::string& node : nodes)
    {
        const auto found = all.find(node);
        if (found != all.end())
            those.insert(*found);
    }
    return those;
}

/// Whether one of `nodes` has something else in `now` than in `before`.
template<typename ByNode>
auto HasNew(const std::vector<std::string>& nodes, const ByNode& before, const ByNode& now) -> bool
{
    return ThoseOf(nodes, before) != ThoseOf(nodes, now);
}

/// For each node of `from` that shows some, the Particles nodes whose dots its preview shows.
auto ParticlesByNode(const model::Graph& flat, const std::map<std::string, std::string>& from)
    -> std::map<std::string, std::vector<std::string>>
{
    const auto first =
        std::ranges::find(flat.nodes, model::NodeType::Particles, &model::Node::type);
    const bool hasNone = first == flat.nodes.end();
    if (hasNone) // most shows: this runs at every step of a drag
        return {};

    std::map<std::string, std::vector<std::string>> byNode;
    for (const auto& [node, shown] : from)
    {
        std::vector<std::string> particles = ParticlesShownBy(flat, shown);
        if (!particles.empty())
            byNode[node] = std::move(particles);
    }
    return byNode;
}

} // namespace

void ObjectPreviews::Follow(const PreviewFrame& frame,
                            bool isEdited,
                            thumbnails::PreviewSchedule& schedule)
{
    const bool isOtherScene = frame.sceneId != m_sceneId;
    if (isOtherScene)
        ForgetAll();

    m_sceneId = frame.sceneId;
    if (isEdited || isOtherScene)
    {
        const model::Graph before = std::move(m_flat);
        const std::map<std::string, std::string> fromBefore = std::move(m_from);
        ReadGraph(*frame.graph);
        MarkEdits(before, fromBefore, frame, schedule);
    }

    MarkMoved(frame, schedule);
    FollowPointer(frame, schedule);
}

void ObjectPreviews::ForgetAll()
{
    m_flat = {};
    m_from.clear();
    m_particles.clear();
    m_dots.clear();
    m_pictures.clear();
    m_shown.clear();
    m_signals.clear();
    m_hovered.clear();
}

void ObjectPreviews::ReadGraph(const model::Graph& graph)
{
    ++m_edition;
    m_from.clear();
    model::FlatGraph flat = model::FlattenGroups(graph);

    for (const model::Node& node : graph.nodes)
    {
        if (!thumbnails::HasObjectPreview(node))
            continue;

        const std::string output = model::SignalKey(node.id, thumbnails::ObjectOutput(node));
        const auto inner = flat.outputs.find(output);
        m_from[node.id] = inner != flat.outputs.end() ? inner->second.first : node.id;
    }

    m_particles = ParticlesByNode(flat.graph, m_from);
    std::erase_if(m_shown, [&](const auto& shown) { return !m_from.contains(shown.first); });
    m_flat = std::move(flat.graph);
}

void ObjectPreviews::MarkEdits(const model::Graph& before,
                               const std::map<std::string, std::string>& fromBefore,
                               const PreviewFrame& frame,
                               thumbnails::PreviewSchedule& schedule)
{
    if (m_from.empty())
        return;

    const std::set<std::string> edited = thumbnails::NodesAfterEdit(before, m_flat);
    for (const auto& [node, from] : m_from)
    {
        const auto old = fromBefore.find(node);
        const bool showsAnother = old != fromBefore.end() && old->second != from;
        if (showsAnother || edited.contains(from))
            schedule.MarkEdited(thumbnails::PreviewKey(m_sceneId, node), frame.now);
    }
}

void ObjectPreviews::MarkMoved(const PreviewFrame& frame, thumbnails::PreviewSchedule& schedule)
{
    const model::SignalValues before = std::exchange(m_signals, frame.signals);
    if (m_from.empty() || before == m_signals)
        return;

    const std::set<std::string> moved = thumbnails::NodesMovedBySignals(m_flat, before, m_signals);
    for (const auto& [node, from] : m_from)
    {
        if (moved.contains(from))
            schedule.MarkMoved(thumbnails::PreviewKey(m_sceneId, node), frame.now);
    }
}

void ObjectPreviews::FollowPointer(const PreviewFrame& frame, thumbnails::PreviewSchedule& schedule)
{
    if (frame.hovered == m_hovered)
        return;

    // It has turned while it was hovered: once more, as a still is seen.
    const std::string left = std::exchange(m_hovered, frame.hovered);
    m_hoveredSince = frame.now;
    if (m_from.contains(left))
        schedule.MarkEdited(thumbnails::PreviewKey(m_sceneId, left), frame.now);
}

auto ObjectPreviews::NeededDots(const PreviewFrame& frame,
                                const thumbnails::PreviewSchedule& schedule) const -> NeededNodes
{
    NeededNodes needed;
    for (const auto& [node, particles] : m_particles)
    {
        if (!schedule.Wants(thumbnails::PreviewKey(m_sceneId, node)))
            continue;

        for (const std::string& each : particles)
            needed[each] = needed[each] || node == frame.hovered;
    }
    return needed;
}

void ObjectPreviews::ShowDots(scene3d::DotsByNode dots,
                              const PreviewFrame& frame,
                              thumbnails::PreviewSchedule& schedule)
{
    const scene3d::DotsByNode before = std::exchange(m_dots, std::move(dots));
    if (before == m_dots)
        return;

    for (const auto& [node, particles] : m_particles)
    {
        if (HasNew(particles, before, m_dots))
            schedule.MarkEdited(thumbnails::PreviewKey(m_sceneId, node), frame.now);
    }
}

auto ObjectPreviews::DotsFor(const std::string& node) const -> scene3d::DotsByNode
{
    const auto particles = m_particles.find(node);
    if (particles == m_particles.end())
        return {};

    return ThoseOf(particles->second, m_dots);
}

auto ObjectPreviews::NeededPictures(const PreviewFrame& frame,
                                    const thumbnails::PreviewSchedule& schedule) const
    -> NeededNodes
{
    NeededNodes needed;
    for (const auto& [node, shown] : m_shown)
    {
        if (!schedule.Wants(thumbnails::PreviewKey(m_sceneId, node)))
            continue;

        for (const std::string& each : shown.pictures)
            needed[each] = needed[each] || node == frame.hovered;
    }
    return needed;
}

void ObjectPreviews::ShowPictures(scene3d::PictureTextures pictures,
                                  const PreviewFrame& frame,
                                  thumbnails::PreviewSchedule& schedule)
{
    const scene3d::PictureTextures before = std::exchange(m_pictures, std::move(pictures));
    if (before == m_pictures)
        return;

    for (const auto& [node, shown] : m_shown)
    {
        if (HasNew(shown.pictures, before, m_pictures))
            schedule.MarkEdited(thumbnails::PreviewKey(m_sceneId, node), frame.now);
    }
}

auto ObjectPreviews::ReadShown(const std::string& node) -> Shown&
{
    Shown& shown = m_shown[node];
    if (shown.edition == m_edition)
        return shown;

    const std::string& from = m_from.at(node);
    shown.edition = m_edition;
    shown.part = thumbnails::PartForObjectPreview(m_flat, from);

    model::Graph shape = thumbnails::UpstreamShape(m_flat, from);
    if (shape == shown.shape)
        return shown;

    shown.shape = std::move(shape);
    shown.compiled.reset();
    return shown;
}

auto ObjectPreviews::JobFor(const std::string& node, const PreviewFrame& frame)
    -> std::optional<thumbnails::ObjectPreviewJob>
{
    if (!m_from.contains(node))
        return std::nullopt;

    Shown& shown = ReadShown(node);
    const scene3d::Scene* compiled = shown.compiled ? &*shown.compiled : nullptr;
    scene3d::DotsByNode dots = DotsFor(node);
    auto scene = thumbnails::SceneForObjectPreview(shown.part, frame.signals, compiled, dots);
    if (!scene)
    {
        shown.words = m_particles.contains(node) ? "no dots" : "nothing to see";
        return std::nullopt;
    }

    shown.words.clear();
    shown.pictures = scene3d::PicturesOn(*scene);

    if (!shown.compiled)
        shown.compiled = scene;

    const bool isHovered = node == m_hovered;
    const double turn = isHovered ? (frame.now - m_hoveredSince) * thumbnails::kObjectTurnSpeed : 0;
    return thumbnails::ObjectPreviewJob{.key = thumbnails::PreviewKey(m_sceneId, node),
                                        .scene = std::move(*scene),
                                        .turn = static_cast<float>(turn),
                                        .dots = std::move(dots),
                                        .pictures = ThoseOf(shown.pictures, m_pictures)};
}

auto ObjectPreviews::WordsFor(const std::string& node) const -> std::string
{
    const auto found = m_shown.find(node);
    return found != m_shown.end() ? found->second.words : std::string();
}

} // namespace gv::app

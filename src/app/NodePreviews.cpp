// The canvas's node previews (NodePreviews.hpp): which the scene has, what each field node shows
// (ObjectPreviews: the 3D objects), and whose turn it is.

#include "app/NodePreviews.hpp"

#include "engine/Engine.hpp"
#include "engine/NodePictures.hpp"
#include "thumbnails/FieldPreview.hpp"
#include "thumbnails/PreviewTriggers.hpp"

#include <set>

namespace gv::app {

namespace {

// The painter copies them pixel for pixel.
static_assert(engine::NodePictures::kWidth == thumbnails::kObjectPreviewWidth);
static_assert(engine::NodePictures::kHeight == thumbnails::kObjectPreviewHeight);

/// The last pictures `nodes` made while the scene was live, those that have one.
/// A preview that waits long to be drawn, behind shaders being compiled, may find another node's
/// newer picture in one: it's redrawn as soon as its own newer one is there.
auto LastPicturesOf(const NeededNodes& nodes, const PreviewFrame& frame) -> scene3d::PictureTextures
{
    scene3d::PictureTextures pictures;
    if (frame.engine == nullptr)
        return pictures;

    for (const auto& [node, isHovered] : nodes)
    {
        const GLuint texture = frame.engine->LastNodePicture(frame.scene, node).texture;
        if (texture != 0)
            pictures[node] = texture;
    }
    return pictures;
}

} // namespace

void NodePreviews::Plan(const PreviewFrame& frame)
{
    m_renderer = frame.renderer;
    m_sceneId = frame.sceneId;
    m_on = frame.on;
    if (m_renderer == nullptr || frame.graph == nullptr)
        return;

    if (!m_on)
        return ForgetAll();

    const auto wants = WantedPreviews(frame);
    m_schedule.SetWanted(wants, frame.now);
    KeepPictures(*frame.graph);
    ForgetGoneNodes(*frame.graph);
    RecordCosts();

    const bool isEdited = *frame.graph != m_lastGraph;
    CompileEditedFields(frame, isEdited);
    FollowNumberWires(frame);
    m_objects.Follow(frame, isEdited, m_schedule);
    const NeededNodes needed = m_objects.NeededDots(frame, m_schedule);
    m_objects.ShowDots(m_dots.Take(frame, needed), frame, m_schedule);
    m_neededPictures = m_objects.NeededPictures(frame, m_schedule);
    m_objects.ShowPictures(LastPicturesOf(m_neededPictures, frame), frame, m_schedule);
    if (isEdited)
        m_lastGraph = *frame.graph;

    SendTurns(frame);
}

void NodePreviews::ForgetAll()
{
    const bool hasForgotten = m_lastGraph == model::Graph{};
    if (hasForgotten)
        return;

    m_schedule.SetWanted({}, 0.0);
    m_fields.clear();
    m_objects.ForgetAll();
    m_neededPictures.clear();
    m_costs.clear();
    m_lastGraph = {};
    m_renderer->Keep({});
}

auto NodePreviews::Shows(const model::Node& node) const -> bool
{
    const bool hasPreview = thumbnails::HasPreview(node) || thumbnails::HasObjectPreview(node);
    return m_on && node.preview && hasPreview;
}

auto NodePreviews::PictureOf(const std::string& node) const -> thumbnails::PreviewPicture
{
    auto found = m_fields.find(KeyOf(node));
    const bool compiled = found != m_fields.end();
    if (compiled && !found->second.program.error.empty())
        return {.error = found->second.program.error};

    const std::string words = m_objects.WordsFor(node);
    if (!words.empty())
        return {.words = words};

    return m_renderer != nullptr ? m_renderer->Get(KeyOf(node)) : thumbnails::PreviewPicture{};
}

auto NodePreviews::DimsOf(const std::string& node) const -> int
{
    auto found = m_fields.find(KeyOf(node));
    const bool compiles = found != m_fields.end() && found->second.program.error.empty();
    return compiles ? found->second.program.dims : 0;
}

auto NodePreviews::KeyOf(const std::string& node) const -> std::string
{
    return thumbnails::PreviewKey(m_sceneId, node);
}

auto NodePreviews::WantedPreviews(const PreviewFrame& frame) const
    -> std::vector<thumbnails::PreviewWant>
{
    std::vector<thumbnails::PreviewWant> wants;
    for (const auto& node : frame.graph->nodes)
    {
        const bool wanted = IsOpenWithPreview(node) && frame.CanSee(node.id);
        if (!wanted)
            continue;

        const auto mode = thumbnails::PreviewModeFor(node.id == frame.hovered);
        wants.push_back({KeyOf(node.id), mode});
    }
    return wants;
}

auto NodePreviews::IsOpenWithPreview(const model::Node& node) const -> bool
{
    return Shows(node) && node.expanded;
}

void NodePreviews::KeepPictures(const model::Graph& graph)
{
    std::vector<std::string> keys;
    for (const auto& node : graph.nodes)
    {
        if (IsOpenWithPreview(node))
            keys.push_back(KeyOf(node.id));
    }

    m_renderer->Keep(std::move(keys));
}

void NodePreviews::ForgetGoneNodes(const model::Graph& graph)
{
    std::set<std::string> keys;
    for (const auto& node : graph.nodes)
        keys.insert(KeyOf(node.id));

    std::erase_if(m_fields, [&](const auto& field) { return !keys.contains(field.first); });
}

void NodePreviews::CompileEditedFields(const PreviewFrame& frame, bool isEdited)
{
    // Every field node, previewed or not, so its badge says 2D or 3D.
    thumbnails::NodesById nodes;
    for (const auto& node : frame.graph->nodes)
    {
        const bool needsCompiling = isEdited || !m_fields.contains(KeyOf(node.id));
        if (!needsCompiling || !thumbnails::HasPreview(node))
            continue;

        if (nodes.empty())
            nodes = thumbnails::NodesWithSignals(*frame.graph, {});
        CompileWhenEdited(frame, node, nodes);
    }
}

void NodePreviews::RecordCosts()
{
    double frameMs = 0.0;
    for (const auto& [key, ms] : m_renderer->TakeCosts())
    {
        m_schedule.RecordCost(key, ms);
        m_costs[key] = m_schedule.CostOf(key);
        frameMs += ms;
    }
    m_gpuGauge.Set(frameMs);
}

auto NodePreviews::CostOf(const std::string& node) const -> std::optional<double>
{
    const auto found = m_costs.find(KeyOf(node));

    if (found == m_costs.end())
        return std::nullopt;

    return found->second;
}

void NodePreviews::CompileWhenEdited(const PreviewFrame& frame,
                                     const model::Node& node,
                                     const thumbnails::NodesById& nodes)
{
    const std::string key = KeyOf(node.id);
    model::Graph shape = thumbnails::UpstreamShape(*frame.graph, node.id);
    auto known = m_fields.find(key);
    const bool sameCode = known != m_fields.end() && known->second.shape == shape;

    FieldPreview& preview = m_fields[key];
    if (!sameCode)
    {
        preview.shape = std::move(shape);
        preview.program = field::Compile(*frame.graph, node.id, thumbnails::PreviewedOutput(node));
        preview.function = field::FunctionGlsl(preview.program, "gvField");
    }

    auto settled = thumbnails::UniformsOf(preview.program, nodes);
    const bool edited = !sameCode || settled != preview.settled;
    if (!edited)
        return;

    preview.settled = std::move(settled);
    preview.uniforms = preview.settled; // Number wires move them again below
    m_schedule.MarkEdited(key, frame.now);
}

void NodePreviews::FollowNumberWires(const PreviewFrame& frame)
{
    if (frame.signals.empty())
        return;

    const auto nodes = thumbnails::NodesWithSignals(*frame.graph, frame.signals);
    for (auto& [key, preview] : m_fields)
    {
        if (!m_schedule.Wants(key))
            continue;

        auto uniforms = thumbnails::UniformsOf(preview.program, nodes);
        if (uniforms == preview.uniforms)
            continue;

        preview.uniforms = std::move(uniforms);
        m_schedule.MarkMoved(key, frame.now);
    }
}

void NodePreviews::SendTurns(const PreviewFrame& frame)
{
    std::vector<thumbnails::PreviewJob> jobs;
    for (const auto& key : m_schedule.TakeTurns(frame.now, kBudgetMs))
    {
        auto job = JobFor(key, frame);
        if (job)
            jobs.push_back(std::move(*job));
    }
    m_renderer->Draw(std::move(jobs));
}

auto NodePreviews::JobFor(const std::string& key, const PreviewFrame& frame)
    -> std::optional<thumbnails::PreviewJob>
{
    const auto field = m_fields.find(key);
    if (field == m_fields.end())
        return m_objects.JobFor(key.substr(m_sceneId.size() + 1), frame);

    const FieldPreview& preview = field->second;
    if (!preview.program.error.empty())
        return std::nullopt;

    return thumbnails::MakeFieldPreviewJob(key, preview.program, preview.function,
                                           preview.uniforms);
}

} // namespace gv::app

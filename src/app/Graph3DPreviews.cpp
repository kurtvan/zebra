// Plans and gives the pictures on the 3D graph's blocks. See Graph3DPreviews.hpp.

#include "app/Graph3DPreviews.hpp"

#include "app/ReadSceneBlocks.hpp"
#include "app/Theme.hpp"
#include "model/Groups.hpp"
#include "model/nodes/FieldMathNode.hpp"
#include "thumbnails/PreviewTriggers.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <algorithm>
#include <utility>

namespace gv::app {

using graphview::ScreenPicture;

auto ShadeOf(const ImVec4& colour) -> graphview::Shade
{
    return {colour.x, colour.y, colour.z, colour.w};
}

namespace {

/// The 2D graph's.
auto ColoursOf(const Theme& theme) -> graphview::ScreenColours
{
    return {.well = ShadeOf(theme.thumbnailWell),
            .chequer = ShadeOf(theme.previewChecker),
            .old = ShadeOf(theme.previewOld),
            .words = ShadeOf(theme.dimText)};
}

/// Where a place in the window (-1..1, upwards) is on the screen (downwards).
auto OnScreen(const graphview::Rect& place, const ScreenRect& pane) -> ScreenRect
{
    const float wide = (pane.right - pane.left) * 0.5f;
    const float tall = (pane.bottom - pane.top) * 0.5f;
    return {pane.left + (place.left + 1.f) * wide, pane.top + (1.f - place.top) * tall,
            pane.left + (place.right + 1.f) * wide, pane.top + (1.f - place.bottom) * tall};
}

/// Adds nodes that pass on, unchanged, the fields `node` makes besides the one it shows.
void AddOtherFields(model::Graph& graph, const model::Node& node)
{
    const auto outputs = model::Outputs(node);
    for (int output = 0; output < static_cast<int>(outputs.size()); ++output)
    {
        const bool isField = outputs[static_cast<size_t>(output)].kind == model::PortKind::Field;
        if (!isField || output == thumbnails::PreviewedOutput(node))
            continue;

        model::Node passOn;
        passOn.id = PictureOfOutput(node.id, output);
        passOn.type = model::NodeType::FieldMath;
        passOn.params = model::FieldMathDefaults(model::FieldOp::Add); // + 0
        graph.nodes.push_back(passOn);
        model::Connect(graph, node.id, passOn.id, 0, {}, output);
    }
}

/// The Library's picture of a preset that has none of its own, or `words`.
auto StandInOf(const NodePictureChoice& shown, const ScreenRect& place, NodeContext& context)
    -> ScreenPicture
{
    if (shown.presetFile.empty())
        return {.words = shown.words};

    const ImVec2 min(place.left, place.top), max(place.right, place.bottom);
    return {.texture = context.Thumbnail(shown.presetFile, min, max),
            .words = shown.words,
            .isStandIn = true};
}

auto PictureOf(const model::Node& node, const ScreenRect& place, NodeContext& context)
    -> ScreenPicture
{
    const std::optional<NodePictureChoice> shown = ChooseNodePicture(node, context);
    if (!shown)
        return {};
    if (!shown->hasOwn)
        return StandInOf(*shown, place, context);

    const NodePictureView& own = shown->own;
    return {.texture = own.texture,
            .shape = own.aspect,
            .isSeeThrough = own.seeThrough,
            .isOld = !own.drawnNow && own.fadingFrom == 0,
            .fadingFrom = own.fadingFrom,
            .mix = own.mix};
}

} // namespace

Graph3DPreviews::Graph3DPreviews(NodePreviews& fields,
                                 ChainPreviews& pictures,
                                 SignalPreviews& signals)
    : m_fields(fields)
    , m_pictures(pictures)
    , m_signals(signals)
{
}

void Graph3DPreviews::RecordSignals(PreviewFrame frame)
{
    FlattenSceneWhenEdited(*frame.graph);
    frame.graph = &m_everyNode;
    m_signals.Plan(frame);
}

auto Graph3DPreviews::HeightsOf(const std::string& node) const -> std::vector<float>
{
    const model::Node* found = m_everyNode.Find(node);
    if (found == nullptr)
        return {};

    const auto shape = thumbnails::SignalShapeOf(*found);
    if (!shape)
        return {};

    const auto source = thumbnails::SignalSourcesOf(*found).front();
    return thumbnails::PlotHeights(m_signals.PictureOf(node, source.output), *shape);
}

auto Graph3DPreviews::RecentOf(const std::string& node, int output) const -> std::vector<float>
{
    const model::Node* found = m_everyNode.Find(node);
    if (found == nullptr)
        return {};

    const std::string key = model::SignalKey(node, output);
    const auto sources = thumbnails::SignalSourcesOf(*found);
    const auto source = std::ranges::find(sources, key, &thumbnails::SignalSource::key);
    return source != sources.end() ? m_signals.PictureOf(node, source->output)
                                   : std::vector<float>{};
}

void Graph3DPreviews::FlattenSceneWhenEdited(const model::Graph& scene)
{
    if (scene == m_scene)
        return;

    m_scene = scene;
    const model::Graph flat = model::Flatten(scene);
    m_everyNode = flat;
    for (const model::Node& node : flat.nodes)
        AddOtherFields(m_everyNode, node);

    for (model::Node& node : m_everyNode.nodes)
        node.expanded = node.preview = true;
}

auto Graph3DPreviews::OwnOf(const std::string& node) const -> ScreenPicture
{
    const thumbnails::PreviewPicture picture = m_fields.PictureOf(node);
    return {.texture = picture.texture, .words = DescribeNoPicture(picture)};
}

auto Graph3DPreviews::Show(const graphview::PicturesSeen& seen, BlockPicturesFrom from)
    -> graphview::ScreenPictures
{
    FlattenSceneWhenEdited(*from.frame.graph);

    std::set<std::string> inSight;
    for (const graphview::PictureSeen& place : seen.places)
        inSight.insert(place.picture);

    from.frame.graph = &m_everyNode;
    from.frame.hovered = seen.underPointer;
    from.frame.inSight = &inSight;
    m_fields.Plan(from.frame);
    m_pictures.Plan(from.frame, from.engine, from.scene, m_fields.NeededPictures());

    graphview::ScreenPictures shown{.colours = ColoursOf(CurrentTheme())};
    for (const graphview::PictureSeen& place : seen.places)
    {
        const model::Node* node = m_everyNode.Find(place.picture);
        if (node == nullptr)
            continue;

        shown.byId[place.picture] =
            thumbnails::HasPreview(*node) || thumbnails::HasObjectPreview(*node)
                ? OwnOf(node->id)
                : PictureOf(*node, OnScreen(place.inWindow, from.pane), from.context);
    }
    return shown;
}

} // namespace gv::app

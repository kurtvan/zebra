// The node canvas's previews: planning each frame's (NodePreviews), the picture under a node's
// title, the title bar's preview switch and 2D/3D badge, and the toolbar's Previews switch.

#include "app/GraphEditor.hpp"

#include "app/GraphHelp.hpp"
#include "app/Help.hpp"
#include "app/Settings.hpp"
#include "app/Shell.hpp"
#include "app/SignalPlot.hpp"
#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "thumbnails/PreviewTriggers.hpp"
#include "thumbnails/SignalHistory.hpp"

#include <algorithm>
#include <chrono>

namespace gv::app {

namespace {

constexpr float kSwitchWidth = 14.f;
constexpr float kBadgeGap = 4.f;
constexpr float kGraphLabelInset = 3.f; //!< From a graph's corner to its output's name.

/// Seconds on a steady clock, for the preview schedule.
auto SecondsNow() -> double
{
    const auto since = std::chrono::steady_clock::now().time_since_epoch();
    return std::chrono::duration<double>(since).count();
}

auto BadgeWidth() -> float
{
    return ImGui::CalcTextSize("3D").x + 6.f;
}

/// A small picture frame: filled while the preview is on.
void PaintSwitchGlyph(ImDrawList* draw, ImVec2 centre, bool on, ImU32 colour)
{
    const ImVec2 min(centre.x - 5.f, centre.y - 3.5f);
    const ImVec2 max(centre.x + 5.f, centre.y + 3.5f);
    if (on)
        draw->AddRectFilled(min, max, colour, 1.5f);
    else
        draw->AddRect(min, max, colour, 1.5f);
}

/// Whether `node` can show a preview of any kind: its picture, a field's, its 3D objects, or a
/// signal's graph or meter.
auto CanPreview(const model::Node& node) -> bool
{
    return thumbnails::HasPicturePreview(node) || thumbnails::HasPreview(node) ||
           thumbnails::HasObjectPreview(node) || thumbnails::SignalShapeOf(node).has_value();
}

} // namespace

auto GraphEditor::MakePreviewFrame(const ShellState& state,
                                   const NodeContext& context,
                                   int scene) const -> PreviewFrame
{
    const bool on = state.settings == nullptr || state.settings->nodePreviews;
    const model::SignalValues levels = on ? context.SignalInputs().levels : model::SignalValues{};

    return {
        .renderer = state.previews,
        .graph = m_graph,
        .sceneId = m_sceneId,
        .engine = state.engine,
        .scene = scene,
        .signals = on ? context.Signals() : model::SignalValues{},
        .levels = levels,
        .hovered = m_hovered ? m_nodeUnderMouse : std::string(),
        .on = on,
        .now = SecondsNow(),
    };
}

void GraphEditor::PlanPreviews(ShellState& state, NodeContext& context, int scene)
{
    const PreviewFrame frame = MakePreviewFrame(state, context, scene);
    m_previews.Plan(frame);
    m_signalPreviews.Plan(frame);
    m_chainPreviews.Plan(frame, state.engine, scene, m_previews.NeededPictures());
}

void GraphEditor::DrawSignalPreview(const model::Node& node, NodeContext& context)
{
    const auto shape = thumbnails::SignalShapeOf(node);
    const float width = context.width;
    const float height = SignalPlotHeight(*shape, width);

    if (*shape == thumbnails::SignalShape::Meter)
    {
        const ImVec2 at = ImGui::GetCursorScreenPos();
        ImGui::Dummy(ImVec2(width, height));

        const ImVec2 corner(at.x + width, at.y + height);
        const auto& samples = m_signalPreviews.PictureOf(node.id);
        DrawSignalMeter(ImGui::GetWindowDrawList(), at, corner, samples, kAudioWire);
        context.Tooltip("How loud this audio is now.");
        return;
    }

    // Several outputs share the one box, a graph each, in pin order.
    const auto sources = thumbnails::SignalSourcesOf(node);
    const float graphHeight = height / static_cast<float>(std::max<size_t>(sources.size(), 1));

    for (const auto& source : sources)
        DrawOutputGraph(node, source, graphHeight, context);
}

void GraphEditor::DrawOutputGraph(const model::Node& node,
                                  const thumbnails::SignalSource& source,
                                  float height,
                                  NodeContext& context)
{
    const float width = context.width;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height));

    ImDrawList* draw = ImGui::GetWindowDrawList();
    const ImVec2 corner(at.x + width, at.y + height);
    const auto& samples = m_signalPreviews.PictureOf(node.id, source.output);
    DrawSignalGraph(draw, at, corner, samples, kNumberWire);

    const bool named = !source.output.empty();
    if (named)
    {
        const std::string label = OutputLabel(source.output);
        const ImVec2 labelAt(at.x + kGraphLabelInset, at.y + kGraphLabelInset);
        draw->AddText(labelAt, ImGui::GetColorU32(kDim), label.c_str());
    }

    context.Tooltip("Its value over the last few seconds. Hover the node to see it move.");
}

void GraphEditor::DrawNodePreview(const model::Node& node, NodeContext& context)
{
    if (m_signalPreviews.Shows(node))
        return DrawSignalPreview(node, context);

    if (m_chainPreviews.Shows(node))
        return DrawNodePicture(node, context);

    if (!m_previews.Shows(node))
        return;

    const float width = context.width;
    const float height = width * thumbnails::kPreviewHeight / thumbnails::kPreviewWidth;
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(width, height));
    const ImVec2 corner(at.x + width, at.y + height);

    // An outline keeps the picture apart from the scene's picture behind the graph.
    const thumbnails::PreviewPicture picture = m_previews.PictureOf(node.id);
    const char* placeholder = DescribeNoPicture(picture);
    const ImU32 outline = ImGui::GetColorU32(CurrentTheme().previewOutline);
    PresetPicture(ImGui::GetWindowDrawList(), at, corner, picture.texture, placeholder, kDim,
                  outline);

    if (!picture.error.empty())
        context.Tooltip(picture.error.c_str());
    else if (!picture.words.empty())
        context.Tooltip(
            "There's nothing here yet that a preview can show. Particles show while their scene is "
            "live and a Camera sees them.");
}

auto GraphEditor::PreviewSwitchWidth(const model::Node& node) -> float
{
    if (!CanPreview(node))
        return 0.f;

    if (!thumbnails::HasPreview(node))
        return kSwitchWidth;

    return BadgeWidth() + kBadgeGap + kSwitchWidth;
}

void GraphEditor::DrawPreviewSwitch(const model::Node& node, NodeContext& context, float height)
{
    if (!CanPreview(node))
        return;

    if (thumbnails::HasPreview(node))
    {
        DrawFieldBadge(node, context, height);
        ImGui::SameLine(0.f, kBadgeGap);
    }

    const ImVec2 at = ImGui::GetCursorScreenPos();
    if (ImGui::InvisibleButton("##preview", ImVec2(kSwitchWidth, height)))
        context.EditOnce(node, node.preview ? "Hide Preview" : "Show Preview",
                         [](model::Node& n) { n.preview = !n.preview; });

    const bool hovered = ImGui::IsItemHovered();
    const ImU32 colour =
        ImGui::GetColorU32(hovered ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim);
    PaintSwitchGlyph(ImGui::GetWindowDrawList(),
                     ImVec2(at.x + kSwitchWidth * 0.5f, at.y + height * 0.5f), node.preview,
                     colour);
    context.Tooltip(node.preview ? "Hide this node's preview" : "Show this node's preview");
}

void GraphEditor::DrawFieldBadge(const model::Node& node, NodeContext& context, float height)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    const float width = BadgeWidth();
    ImGui::Dummy(ImVec2(width, height));

    const int dims = m_previews.DimsOf(node.id);
    if (dims == 0)
        return;

    const char* text = dims == 3 ? "3D" : "2D";
    const ImVec2 size = ImGui::CalcTextSize(text);
    const ImVec2 min(at.x, at.y + (height - size.y) * 0.5f - 1.f);
    const ImVec2 max(at.x + width, min.y + size.y + 2.f);
    ImDrawList* draw = ImGui::GetWindowDrawList();
    draw->AddRect(min, max, ImGui::GetColorU32(kDim), 3.f);
    draw->AddText(ImVec2(at.x + 3.f, min.y + 1.f), ImGui::GetColorU32(kDim), text);
    context.Tooltip(dims == 3 ? "A 3D field: it changes along z too."
                              : "A 2D field: the same all along z.");
}

void GraphEditor::DrawPreviewsToggle(Settings* settings, AppActions& actions)
{
    if (settings == nullptr)
        return;

    ImGui::SameLine(0.f, 16.f);
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 1));

    if (ImGui::Checkbox("Previews", &settings->nodePreviews))
        actions.SettingsChanged();

    ImGui::PopStyleVar();
    ExplainItem(help::kPreviews);
}

} // namespace gv::app

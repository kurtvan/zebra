// What a node's rows look like in the Node settings pane (PaneNodeContext.hpp): a dot where a wire
// goes in, in place of a pin, and names in full.

#include "app/PaneNodeContext.hpp"

#include "app/Help.hpp"
#include "app/Widgets.hpp"
#include "app/WireLook.hpp"
#include "app/nodes/ChoiceRow.hpp"

#include <imgui_internal.h>

namespace gv::app {

namespace {

constexpr float kDotRadius = 3.5f;
constexpr float kDotRoom = 12.f; //!< Before a row, wired or not, so the rows line up.

/// Room for a dot at the start of a row `height` high, filled in the wire's colour if `wired`.
void DrawWireDot(model::PortKind kind, bool wired, float height)
{
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::Dummy(ImVec2(kDotRoom, height));

    if (!wired)
        return;

    const ImVec2 middle(at.x + kDotRadius + 1.f, at.y + height * 0.5f);
    const ImU32 colour = ImGui::GetColorU32(WireColor(kind));
    ImGui::GetWindowDrawList()->AddCircleFilled(middle, kDotRadius, colour);
}

} // namespace

auto PaneNodeContext::WiredFrom(const model::Node& node, const InputSpec& spec) const
    -> const model::Node*
{
    return m_wiresOf->SceneGraph().Upstream(node.id, spec.input, spec.texture);
}

void PaneNodeContext::ParamPin(const model::Node& node, const InputSpec& spec)
{
    const model::Node* from = WiredFrom(node, spec);
    DrawWireDot(spec.kind, from != nullptr, ImGui::GetFrameHeight());

    if (from == nullptr)
        return;

    const std::string what = spec.label + ": wired from " + model::Label(*from) + ".";
    Tooltip(what.c_str());
}

auto PaneNodeContext::InputRow(const model::Node& node, const InputSpec& spec) -> RowClick
{
    const float height = ImGui::GetTextLineHeight() + 4.f;
    const model::Node* from = WiredFrom(node, spec);
    RowClick click = RowClick::None;

    ImGui::BeginGroup(); // so the row's tip is found anywhere along it
    DrawWireDot(spec.kind, from != nullptr, height);
    ImGui::SameLine(0.f, 4.f);

    if (spec.choice)
    {
        click = DrawChoiceRow(spec, ImGui::GetContentRegionAvail().x, height, true);
    }
    else
    {
        const std::string source = from != nullptr ? model::Label(*from) : "not wired";
        ImGui::TextUnformatted(spec.label.c_str());
        ImGui::SameLine();
        ImGui::TextColored(kDim, "%s", source.c_str());
    }

    ImGui::EndGroup();
    return click;
}

void PaneNodeContext::OpenPopup(const model::Node&, int kind)
{
    m_openedPopup = kind;
    NotePopupPlace();
}

void PaneNodeContext::Explain(const HelpText& help)
{
    const bool dragging = ImGui::IsMouseDragging(ImGuiMouseButton_Left);

    if (HelpIsShowing() || !dragging)
        ExplainItem(help);
}

auto PaneNodeContext::Wheel(ImVec2 min, ImVec2 max) -> float
{
    const bool pointedAt = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(min, max);

    if (!pointedAt)
        return 0.f;

    // The list scrolls, not the pane it's in.
    ImGui::SetKeyOwner(ImGuiKey_MouseWheelY, ImGui::GetID("node-list"));
    return ImGui::GetIO().MouseWheel;
}

auto PaneNodeContext::ToScreen(ImVec2 point) const -> ImVec2
{
    return point; // the pane isn't zoomed
}

auto PaneNodeContext::VisibleArea() const -> ScreenRect
{
    const ImRect& visible = ImGui::GetCurrentWindow()->ClipRect;
    return {visible.Min.x, visible.Min.y, visible.Max.x, visible.Max.y};
}

} // namespace gv::app

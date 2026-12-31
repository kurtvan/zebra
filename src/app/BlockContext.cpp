// Drawing a node's own controls on a block. See BlockContext.hpp.

#include "app/BlockContext.hpp"

#include "app/nodes/ChoiceRow.hpp"
#include "app/nodes/ColourPicker.hpp"

#include <imgui_canvas.h>

namespace gv::app {

BlockContext::BlockContext(NodeContext& app, const model::SignalValues& signals)
    : LevelEditor(app, app.SceneGraph(), signals, {})
    , m_app(app)
{
}

auto BlockContext::SceneGraph() const -> const model::Graph&
{
    return m_app.SceneGraph();
}

void BlockContext::EditGraph(const std::function<void(model::Graph&)>& change, const char* label)
{
    m_app.EditGraph(change, label);
}

void BlockContext::EditPerformance(
    const std::function<void(model::Performance&, model::Graph&)>& change,
    const char* label)
{
    m_app.EditPerformance(change, label);
}

auto BlockContext::OnScreen(ImVec2 point) const -> ImVec2
{
    return canvas != nullptr ? canvas->FromLocal(point) : point;
}

auto BlockContext::Thumbnail(const Path& preset, ImVec2 min, ImVec2 max) -> unsigned int
{
    return m_app.Thumbnail(preset, OnScreen(min), OnScreen(max));
}

/// Only its label, for one that's chosen by a click: the 3D graph writes the others itself.
auto BlockContext::InputRow(const Node&, const InputSpec& spec) -> RowClick
{
    return DrawChoiceRow(spec, width, ImGui::GetFrameHeight(), true);
}

/// The 3D graph has it, on the block's side. So the row starts where it would without one.
void BlockContext::ParamPin(const Node&, const InputSpec&)
{
    constexpr float kAfterPin = 4.f; // what NodeUi leaves
    const ImVec2 at = ImGui::GetCursorScreenPos();
    ImGui::SetCursorScreenPos({at.x - kAfterPin, at.y});
    ImGui::Dummy({0.f, ImGui::GetFrameHeight()});
}

/// The last item is what it's opened from: the picker goes beside it.
void BlockContext::OpenPopup(const Node&, int kind)
{
    asksFor = BlockList{node, kind};
    ColourPicker().besideMin = OnScreen(ImGui::GetItemRectMin());
    ColourPicker().besideMax = OnScreen(ImGui::GetItemRectMax());
}

void BlockContext::Explain(const HelpText& help)
{
    if (!ImGui::IsItemHovered(ImGuiHoveredFlags_AllowWhenDisabled))
        return;

    if (HelpIsShowing())
        return ExplainArea(help, OnScreen(ImGui::GetItemRectMin()),
                           OnScreen(ImGui::GetItemRectMax()));

    if (canvas != nullptr) // a tip isn't zoomed
        canvas->Suspend();
    ExplainItem(help);
    if (canvas != nullptr)
        canvas->Resume();
}

auto BlockContext::Wheel(ImVec2 min, ImVec2 max) -> float
{
    const bool isPointedAt = ImGui::IsWindowHovered() && ImGui::IsMouseHoveringRect(min, max);
    return isPointedAt ? ImGui::GetIO().MouseWheel : 0.f;
}

} // namespace gv::app

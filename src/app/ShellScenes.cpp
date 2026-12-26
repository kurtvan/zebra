// The Scenes pane around its rows: the toolbar (Add, Duplicate, Delete, Renumber CCs), the renumber dialog,
// presets dropped below the rows, moving a dragged row, and the list's keys. The rows are in ShellSceneRows.cpp.

#include "app/Shell.hpp"

#include "app/DuplicateKey.hpp"
#include "app/Help.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>

namespace gv::app {

namespace {

/// True if every scene's CC value is its position in the list.
auto CcValuesInListOrder(const model::Performance& performance) -> bool
{
    for (size_t i = 0; i < performance.scenes.size(); ++i)
    {
        if (performance.scenes[i].cc20Value != static_cast<int>(i))
            return false;
    }
    return true;
}

void DrawDeleteSceneButton(Shell::SceneListFrame& frame, AppActions& actions)
{
    const bool clicked = ImGui::Button("Delete");
    const char* why = frame.count == 0 ? "There are no scenes yet." : "";
    ExplainItemWithOption(help::WithNow(help::kDeleteScene, why));

    if (!clicked)
        return;

    auto edited = frame.performance;
    if (model::DeleteScene(edited, frame.selected))
    {
        QueueSceneEdit(frame, actions, std::move(edited), "Delete Scene");
        frame.selected = std::min(frame.selected, frame.count - 2);
    }
}

/// Opens the Renumber CCs dialog; disabled while the CC values already follow the list.
void DrawRenumberButton(const model::Performance& performance)
{
    const bool inOrder = CcValuesInListOrder(performance);
    ImGui::BeginDisabled(inOrder);

    if (ImGui::Button("Renumber CCs"))
        ImGui::OpenPopup("Renumber CCs?");
    ImGui::EndDisabled();

    const char* why = inOrder ? "They already follow the list." : "";
    ExplainItem(help::WithNow(help::kRenumberCcs, why));
}

/// Every scene with its CC value now and after renumbering; the ones that change stand out.
void DrawRenumberTable(const model::Performance& performance)
{
    if (!ImGui::BeginTable("renumber", 3, ImGuiTableFlags_RowBg | ImGuiTableFlags_ScrollY | ImGuiTableFlags_SizingStretchProp, ImVec2(0, 300)))
        return;
    ImGui::TableSetupScrollFreeze(0, 1);
    ImGui::TableSetupColumn("Scene", ImGuiTableColumnFlags_WidthStretch);
    ImGui::TableSetupColumn("Now", ImGuiTableColumnFlags_WidthFixed, 50.f);
    ImGui::TableSetupColumn("New", ImGuiTableColumnFlags_WidthFixed, 50.f);
    ImGui::TableHeadersRow();
    for (int i = 0; i < static_cast<int>(performance.scenes.size()); ++i)
    {
        const auto& scene = performance.scenes[static_cast<size_t>(i)];
        const bool changes = scene.cc20Value != i;
        ImGui::TableNextRow();
        ImGui::TableNextColumn();
        ImGui::TextColored(changes ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim, "%s", scene.DisplayName().c_str());
        ImGui::TableNextColumn();
        ImGui::TextColored(changes ? ImGui::GetStyleColorVec4(ImGuiCol_Text) : kDim, "%d", scene.cc20Value);
        ImGui::TableNextColumn();
        ImGui::TextColored(changes ? kAmber : kDim, "%d", i);
    }
    ImGui::EndTable();
}

/// The Renumber CCs? dialog: what changes, then Renumber or Cancel.
void DrawRenumberDialog(const model::Performance& performance, AppActions& actions)
{
    ImGui::SetNextWindowSizeConstraints(ImVec2(360, 0), ImVec2(560, 520));
    if (!ImGui::BeginPopupModal("Renumber CCs?", nullptr, ImGuiWindowFlags_AlwaysAutoResize))
        return;
    ImGui::TextUnformatted("Each scene gets the CC value of its position in the list.");
    ImGui::TextColored(kAmber, "Update anything that sends CC 20 (e.g. Ableton clips) to the new values.");
    ImGui::Spacing();
    DrawRenumberTable(performance);
    ImGui::Spacing();
    const bool renumber = ImGui::Button("Renumber");
    ExplainItem(help::kRenumberConfirm);

    if (renumber)
    {
        auto edited = performance;
        if (model::RenumberCc20(edited) > 0)
            actions.Edit(std::move(edited), "Renumber CCs");
        ImGui::CloseCurrentPopup();
    }
    ImGui::SameLine();
    const bool cancel = ImGui::Button("Cancel");
    ExplainItem(help::kRenumberCancel);

    if (cancel || ImGui::IsKeyPressed(ImGuiKey_Escape))
        ImGui::CloseCurrentPopup();
    ImGui::EndPopup();
}

} // namespace

void QueueSceneEdit(Shell::SceneListFrame& frame, AppActions& actions, model::Performance edited, std::string label)
{
    frame.pendingEdit = [&actions, edited = std::move(edited), label = std::move(label)]() mutable { actions.Edit(std::move(edited), label); };
}

void Shell::DrawScenes(ShellState& state, AppActions& actions)
{
    ImGui::Begin(kScenes);
    ExplainPane(help::kScenesPane);
    const auto& performance = state.document->Get();
    const int count = static_cast<int>(performance.scenes.size());
    int& selected = *state.selectedScene;
    selected = count > 0 ? std::clamp(selected, 0, count - 1) : -1;
    SceneListFrame frame{performance, selected, count};

    DrawSceneToolbar(frame, actions);
    DrawRenumberDialog(performance, actions);
    if (count == 0)
    {
        ImGui::Spacing();
        ImGui::TextColored(kDim, "No scenes yet. Add one, or drop .milk presets here.");
    }
    frame.live = state.engine->LiveScene();
    frame.pending = state.engine->PendingScene();
    if (count > 0)
        DrawSceneTable(state, actions, frame);
    if (frame.pendingEdit)
    {
        // The rest of this panel reads `performance`, which the edit just replaced; it draws again next frame.
        frame.pendingEdit();
        ImGui::End();
        return;
    }
    AcceptPresetDropOnSceneList(state, actions, frame);
    MoveDraggedScene(actions, frame);
    ApplySceneListKeys(actions, frame);
    AcceptDroppedFiles(state, actions, frame.hoveredScene);
    ImGui::End();
}

void Shell::DrawSceneToolbar(SceneListFrame& frame, AppActions& actions)
{
    DrawAddSceneButton(frame, actions);
    ImGui::SameLine();
    ImGui::BeginDisabled(frame.selected < 0);
    DrawDuplicateSceneButton(frame, actions);
    ImGui::SameLine();
    DrawDeleteSceneButton(frame, actions);
    ImGui::EndDisabled();
    ImGui::SameLine();
    DrawRenumberButton(frame.performance);
    ImGui::SameLine();
    ImGui::TextColored(kDim, "%d / %d", frame.count, model::kMaxScenes);
    ExplainItemWithOption(help::kSceneCount);
}

void Shell::DrawAddSceneButton(SceneListFrame& frame, AppActions& actions)
{
    if (ImGui::Button("Add"))
    {
        auto edited = frame.performance;
        const int selected = frame.selected;
        const auto preset = selected >= 0 ? frame.performance.scenes[static_cast<size_t>(selected)].FirstPreset() : std::filesystem::path();
        const int index = model::AddScene(edited, selected, preset);
        if (index >= 0)
        {
            QueueSceneEdit(frame, actions, std::move(edited), "Add Scene");
            frame.selected = index;
            m_scrollToScene = index;
        }
    }

    const char* why = frame.count >= model::kMaxScenes ? "The show is full." : "";
    ExplainItem(help::WithNow(help::kAddScene, why));
}

void Shell::DrawDuplicateSceneButton(SceneListFrame& frame, AppActions& actions)
{
    if (ImGui::Button("Duplicate"))
    {
        auto edited = frame.performance;
        const int index = model::DuplicateScene(edited, frame.selected);
        if (index >= 0)
        {
            QueueSceneEdit(frame, actions, std::move(edited), "Duplicate Scene");
            frame.selected = index;
            m_scrollToScene = index;
        }
    }

    const char* why = frame.count == 0 ? "There are no scenes yet." : "";
    ExplainItem(help::WithNow(help::kDuplicateScene, why));
}

void Shell::AcceptPresetDropOnSceneList(ShellState& state, AppActions& actions, const SceneListFrame& frame)
{
    if (frame.hoveredScene >= 0 || ImGui::GetDragDropPayload() == nullptr || !ImGui::GetDragDropPayload()->IsDataType(kPresetDragPayload))
        return;
    ImGuiWindow* window = ImGui::GetCurrentWindow();
    if (ImGui::BeginDragDropTargetCustom(window->InnerRect, window->ID))
    {
        if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload(kPresetDragPayload))
            AssignPreset(state, actions, static_cast<const char*>(payload->Data), -1);
        ImGui::EndDragDropTarget();
    }
}

void Shell::MoveDraggedScene(AppActions& actions, SceneListFrame& frame)
{
    if (frame.moveFrom < 0 || frame.moveTo < 0 || frame.moveFrom == frame.moveTo)
        return;
    auto edited = frame.performance;
    if (model::MoveScene(edited, frame.moveFrom, frame.moveTo))
    {
        actions.Edit(std::move(edited), "Move Scene");
        frame.selected = frame.moveTo;
    }
}

void Shell::ApplySceneListKeys(AppActions& actions, SceneListFrame& frame)
{
    // Only when the scene list has focus and no text field is active.
    if (!ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows) || ImGui::GetIO().WantTextInput || frame.count <= 0)
        return;
    int& selected = frame.selected;
    if (ImGui::IsKeyPressed(ImGuiKey_DownArrow))
        m_scrollToScene = selected = std::min(selected + 1, frame.count - 1);
    if (ImGui::IsKeyPressed(ImGuiKey_UpArrow))
        m_scrollToScene = selected = std::max(selected - 1, 0);
    if (ImGui::IsKeyPressed(ImGuiKey_Enter, false) || ImGui::IsKeyPressed(ImGuiKey_KeypadEnter, false))
        actions.Trigger(selected);
    const ImGuiIO& io = ImGui::GetIO();
    if ((ImGui::IsKeyPressed(ImGuiKey_Backspace, false) || ImGui::IsKeyPressed(ImGuiKey_Delete, false)) && selected >= 0)
        DeleteSelectedScene(actions, frame);
    else if (RouteDuplicateKey(KeyFocus::SceneList, io.KeySuper || io.KeyCtrl, io.KeyShift, io.KeyAlt, io.WantTextInput) == DuplicateTarget::Scene &&
             ImGui::IsKeyPressed(ImGuiKey_D, false) && selected >= 0)
        DuplicateSelectedScene(actions, frame);
}

void Shell::DeleteSelectedScene(AppActions& actions, SceneListFrame& frame)
{
    auto edited = frame.performance;
    if (model::DeleteScene(edited, frame.selected))
    {
        actions.Edit(std::move(edited), "Delete Scene");
        frame.selected = std::min(frame.selected, frame.count - 2);
    }
}

void Shell::DuplicateSelectedScene(AppActions& actions, SceneListFrame& frame)
{
    auto edited = frame.performance;
    if (const int index = model::DuplicateScene(edited, frame.selected); index >= 0)
    {
        actions.Edit(std::move(edited), "Duplicate Scene");
        m_scrollToScene = frame.selected = index;
    }
}

void Shell::StepScenesWithKeys(const ShellState& state, AppActions& actions)
{
    // Left/Right trigger the previous/next scene from anywhere (not while typing), even with the scene list hidden.
    const int count = static_cast<int>(state.document->Get().scenes.size());
    if (ImGui::GetIO().WantTextInput || count <= 0)
        return;
    const int pending = state.engine->PendingScene();
    const int current = pending >= 0 ? pending : state.engine->LiveScene();
    if (ImGui::IsKeyPressed(ImGuiKey_RightArrow, false) || ImGui::IsKeyPressed(ImGuiKey_PageDown, false))
        actions.Trigger(std::min(current + 1, count - 1));
    if (ImGui::IsKeyPressed(ImGuiKey_LeftArrow, false) || ImGui::IsKeyPressed(ImGuiKey_PageUp, false))
        actions.Trigger(std::max(current - 1, 0));
}

} // namespace gv::app

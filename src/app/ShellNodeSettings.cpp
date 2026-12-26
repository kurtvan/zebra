// The Node settings pane: a window docked with the Scene and Setup panes, holding the selected
// node's settings (GraphEditorSettings.cpp draws them). It comes to the front when the editor view
// opens.

#include "app/Shell.hpp"

#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"

#include <imgui_internal.h>

namespace gv::app {

namespace {

/// Puts the window being drawn at the front of its tabs, leaving the keyboard where it was.
void SelectOwnTab()
{
    const ImGuiWindow* window = ImGui::GetCurrentWindow();
    ImGuiDockNode* dock = window->DockNode;

    if (dock != nullptr && dock->TabBar != nullptr)
        dock->TabBar->NextSelectedTabId = window->TabId;
}

} // namespace

void Shell::DrawNodeSettings(ShellState& state, AppActions& actions)
{
    DockBesideOnFirstUse(kNodeSettings, kProperties); // layouts from before it existed

    const bool viewOpen = state.editorView != nullptr && *state.editorView;

    if (viewOpen && !m_editorViewWasOpen)
        m_showNodeSettingsTab = 2; // a window drawn for the first time takes a frame to dock

    m_editorViewWasOpen = viewOpen;
    const bool selectionDue = m_showNodeSettingsTab > 0 && --m_showNodeSettingsTab == 0;

    // Appearing, it leaves the Scene pane in front.
    const bool visible = ImGui::Begin(kNodeSettings, nullptr, ImGuiWindowFlags_NoFocusOnAppearing);
    ExplainPane(help::kNodeSettingsPane);

    if (selectionDue)
        SelectOwnTab();

    if (visible)
        DrawNodeSettingsOrHint(state, actions);

    ImGui::End();
}

void Shell::DrawNodeSettingsOrHint(ShellState& state, AppActions& actions)
{
    const int scene = *state.selectedScene;
    const int sceneCount = static_cast<int>(state.document->Get().scenes.size());
    const bool sceneSelected = scene >= 0 && scene < sceneCount;

    if (!sceneSelected)
    {
        DimTextWrapped("%s", "Select a scene, then a node, to see its settings here.");
        return;
    }

    m_graph.DrawNodeSettings(state, actions, scene);
}

} // namespace gv::app

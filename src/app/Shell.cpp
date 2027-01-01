// The editor window's frame: lays out the dock areas (left, right, bottom), calls each panel's Draw and draws the
// collapsed-area strips and hide buttons. The panels themselves are in Shell*.cpp (see docs/code-map.md).

#include "app/Shell.hpp"

#include "app/Help.hpp"
#include "app/PaneDocking.hpp"
#include "app/PaneHelp.hpp"
#include "app/ShellPanels.hpp"
#include "app/Widgets.hpp"
#include "common/Profiler.hpp"

#include <imgui.h>
#include <imgui_internal.h>

#include <algorithm>
#include <string>
#include <vector>

namespace gv::app {

namespace {

/// The windows each collapsible area holds (by PaneArea). A window dragged elsewhere still collapses with its area.
const std::vector<const char*> kPaneWindows[kPaneAreaCount] = {
    {kScenes},
    {kProperties, kSetup, kNodeSettings},
    {kLibrary, kTimelineWindow, kNodes, kStatus, kMessages},
};

struct PaneAreaInfo
{
    const char* name; //!< For tooltips: "Hide <name>".
    const char* shortcut;
    ImGuiDir hideArrow; //!< The window edge the area goes to when hidden.
};
constexpr PaneAreaInfo kPaneAreas[kPaneAreaCount] = {
    {"Scenes", "Cmd+1", ImGuiDir_Left},
    {"Scene and Setup", "Cmd+2", ImGuiDir_Right},
    {"Library, Timeline, Nodes, Status and Messages", "Cmd+3", ImGuiDir_Down},
};

auto Opposite(ImGuiDir dir) -> ImGuiDir
{
    switch (dir)
    {
        case ImGuiDir_Left:
            return ImGuiDir_Right;
        case ImGuiDir_Right:
            return ImGuiDir_Left;
        case ImGuiDir_Down:
            return ImGuiDir_Up;
        default:
            return ImGuiDir_Down;
    }
}

/// One collapsed area's strip on the window's edge, with the arrow button that brings it back.
void DrawCollapsedStrip(PaneLayout& panes, PaneArea area, AppActions& actions)
{
    const PaneAreaInfo& info = kPaneAreas[static_cast<size_t>(area)];
    const float thickness = ImGui::GetFrameHeight() + 6.f;
    const std::string stripName = "##collapsed" + std::to_string(static_cast<int>(area)); // window names ignore PushID
    if (ImGui::BeginViewportSideBar(stripName.c_str(), ImGui::GetMainViewport(), info.hideArrow, thickness,
                                    ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoDecoration))
    {
        if (ImGui::ArrowButton("##show", Opposite(info.hideArrow)))
        {
            panes.Toggle(area);
            actions.SettingsChanged();
        }
        if (ImGui::IsItemHovered())
            ShowTip("Show %s (%s)", info.name, info.shortcut);
        if (area == PaneArea::Bottom)
        {
            ImGui::SameLine();
            ImGui::AlignTextToFramePadding();
            ImGui::TextColored(kDim, "%s", info.name);
        }
    }
    ImGui::End();
}

/// Area `a`'s hide button, in the tab bar being amended. Returns true when clicked.
auto DrawHideButton(int a) -> bool
{
    ImGui::PushID(a);
    const bool hide = ImGui::TabItemButton("   ", ImGuiTabItemFlags_Trailing | ImGuiTabItemFlags_NoTooltip);
    const bool hovered = ImGui::IsItemHovered();
    const ImVec2 min = ImGui::GetItemRectMin();
    const ImVec2 max = ImGui::GetItemRectMax();
    const float size = ImGui::GetFontSize();
    ImGui::RenderArrow(ImGui::GetWindowDrawList(), ImVec2((min.x + max.x - size * 0.7f) * 0.5f, (min.y + max.y - size * 0.7f) * 0.5f),
                       ImGui::GetColorU32(hovered ? ImGuiCol_Text : ImGuiCol_TextDisabled), kPaneAreas[a].hideArrow, 0.7f);
    if (hovered)
        ShowTip("Hide %s (%s)", kPaneAreas[a].name, kPaneAreas[a].shortcut);
    ImGui::PopID();
    return hide;
}

} // namespace

void DockBesideOnFirstUse(const char* window, const char* neighbour)
{
    if (ImGui::FindWindowSettingsByID(ImHashStr(window)) != nullptr)
        return;

    const ImGuiWindow* beside = ImGui::FindWindowByName(neighbour);

    if (beside != nullptr && beside->DockId != 0)
        ImGui::SetNextWindowDockID(beside->DockId, ImGuiCond_FirstUseEver);
}

void DockWithLibraryOnFirstUse(const char* window)
{
    DockBesideOnFirstUse(window, kLibrary);
}

void Shell::Draw(ShellState& state, AppActions& actions)
{
    using profiler::RunInZone;

    LoadDeviceListsOnce();
    RunInZone("Shell: status bar", [&] { DrawStatusBar(state, actions); });
    DrawCollapsedStrips(state, actions); // before the dockspace: they take their room from it
    const ImGuiID dockspace = ImGui::DockSpaceOverViewport();
    BuildLayoutOnce(dockspace);

    m_gridVisible.clear();
    m_gridPrefetch.clear();
    m_graph.ClearWantedThumbnails();

    DrawPanes(state, actions);
    DrawHideButtons(state, actions);
    RunInZone("Shell: render dialog", [&] { m_renderDialog.Draw(state, actions); });
    RunInZone("Shell: send wanted thumbnails", [&] { SendWantedThumbnails(state); });
}

void Shell::DrawPanes(ShellState& state, AppActions& actions)
{
    using profiler::RunInZone;

    // A collapsed area's windows aren't submitted: ImGui keeps their empty dock node, size and tab
    // order, and the Graph takes its space until they come back.
    const PaneLayout& panes = state.settings->panes;
    const bool rightOpen = !panes.IsCollapsed(PaneArea::Right);
    const bool bottomOpen = !panes.IsCollapsed(PaneArea::Bottom);

    RunInZone("Shell: Scenes pane", [&] { DrawLeftArea(state, actions); });
    RunWindowKeys(state, actions);

    if (rightOpen)
        RunInZone("Shell: Scene pane", [&] { DrawSceneProperties(state, actions); });

    RunInZone("Shell: Graph pane", [&] { DrawGraph(state, actions); });

    if (rightOpen)
    {
        RunInZone("Shell: Setup pane", [&] { DrawSetup(state, actions); });
        RunInZone("Shell: Node settings pane", [&] { DrawNodeSettings(state, actions); });
    }

    if (bottomOpen)
        DrawBottomArea(state, actions);
}

void Shell::BuildLayoutOnce(unsigned int dockspace)
{
    if (m_layoutBuilt)
        return;

    BuildDefaultLayout(dockspace);
    m_layoutBuilt = true;
}

void Shell::RunWindowKeys(ShellState& state, AppActions& actions)
{
    const bool editingLocked = state.render != nullptr; // the render dialog locks these keys too

    if (editingLocked)
        return;

    StepScenesWithKeys(state, actions);
    GraphEditor::ReadEditorViewKey(state);
    m_timeline.PlayWithSpace(state, actions, m_graph.IsPointerOver3D());
}

void Shell::LoadDeviceListsOnce()
{
    if (m_listsLoaded)
        return;
    m_audioDevices = io::AudioInput::ListDevices();
    m_outputDevices = io::AudioOutput::ListDevices();
    m_listsLoaded = true;
}

void Shell::DrawLeftArea(ShellState& state, AppActions& actions)
{
    if (!state.settings->panes.IsCollapsed(PaneArea::Left))
    {
        DrawScenes(state, actions);
        return;
    }
    const int count = static_cast<int>(state.document->Get().scenes.size());
    *state.selectedScene = count > 0 ? std::clamp(*state.selectedScene, 0, count - 1) : -1;
    AcceptDroppedFiles(state, actions, -1);
}

void Shell::DrawBottomArea(ShellState& state, AppActions& actions)
{
    using profiler::RunInZone;

    RunInZone("Shell: Library pane", [&] { DrawLibrary(state, actions); });

    // Layouts saved before the Timeline existed don't place it.
    DockWithLibraryOnFirstUse(kTimelineWindow);
    RunInZone("Shell: Timeline pane", [&] { m_timeline.Draw(state, actions); });

    RunInZone("Shell: Nodes pane", [&] { DrawNodes(state, actions); });
    RunInZone("Shell: Status pane", [&] { DrawStatus(state); });
    RunInZone("Shell: Messages pane", [&] { DrawMessages(state); });
}

void Shell::SendWantedThumbnails(const ShellState& state)
{
    // The canvas's preset nodes first, then the browser's tiles; tiny or off-screen nodes keep theirs.
    if (state.thumbnails == nullptr)
        return;
    auto visible = m_graph.WantedThumbnails();
    visible.insert(visible.end(), m_gridVisible.begin(), m_gridVisible.end());
    state.thumbnails->SetWanted(std::move(visible), std::move(m_gridPrefetch), m_graph.KeptThumbnails());
}

void Shell::BuildDefaultLayout(unsigned int dockspace)
{
    const ImGuiDockNode* node = ImGui::DockBuilderGetNode(dockspace);
    const bool hasSavedLayout = node != nullptr && !node->IsLeafNode();

    if (hasSavedLayout)
    {
        // From before the picture moved behind the Graph: the Graph takes the Preview's place in
        // the centre.
        TakeRetiredWindowsPlace(kGraph, kOldPreview);
        // From before the Library: it takes the Presets panel's place.
        DockInPlaceOf(kLibrary, kOldPresets);
        return;
    }

    DockDefaultWindows(dockspace);
    m_showBrowserTab = 2; // the Library, not the last docked tab, in front (after docking settles)
}

void Shell::DockDefaultWindows(unsigned int dockspace)
{
    ImGui::DockBuilderRemoveNode(dockspace);
    ImGui::DockBuilderAddNode(dockspace, ImGuiDockNodeFlags_DockSpace);
    ImGui::DockBuilderSetNodeSize(dockspace, ImGui::GetMainViewport()->WorkSize);

    ImGuiID center = dockspace;
    const ImGuiID left =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Left, 0.27f, nullptr, &center);
    const ImGuiID right =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Right, 0.31f, nullptr, &center);
    const ImGuiID bottom =
        ImGui::DockBuilderSplitNode(center, ImGuiDir_Down, 0.40f, nullptr, &center);

    ImGui::DockBuilderDockWindow(kScenes, left);

    for (const char* window : {kProperties, kSetup, kNodeSettings})
        ImGui::DockBuilderDockWindow(window, right);

    for (const char* window : {kLibrary, kTimelineWindow, kNodes, kStatus, kMessages})
        ImGui::DockBuilderDockWindow(window, bottom);

    ImGui::DockBuilderDockWindow(kGraph, center);
    ImGui::DockBuilderFinish(dockspace);
}

void Shell::DrawGraph(ShellState& state, AppActions& actions)
{
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(6, 6));
    const bool open = ImGui::Begin(kGraph);
    ImGui::PopStyleVar();
    ExplainPane(help::kGraphPane);

    if (open)
        DrawGraphOrHint(state, actions);

    ImGui::End();
}

void Shell::DrawGraphOrHint(ShellState& state, AppActions& actions)
{
    const int index = *state.selectedScene;
    const int sceneCount = static_cast<int>(state.document->Get().scenes.size());
    const bool sceneSelected = index >= 0 && index < sceneCount;

    if (!sceneSelected)
    {
        ImGui::TextColored(kDim, "Select a scene to see its graph.");
        return;
    }

    if (!state.nodeToSelect.empty())
        m_graph.FocusNode(state.document->Get().scenes[static_cast<size_t>(index)].id,
                          state.nodeToSelect);

    m_graph.Draw(state, actions, index);
    AcceptPresetDropOnPicture(state, actions);
}

void Shell::DrawCollapsedStrips(ShellState& state, AppActions& actions)
{
    PaneLayout& panes = state.settings->panes;
    constexpr PaneArea kOrder[] = {PaneArea::Bottom, PaneArea::Left, PaneArea::Right}; // the bottom strip spans the width
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(3, 3));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(4, 4));
    for (const PaneArea area : kOrder)
    {
        if (panes.IsCollapsed(area))
            DrawCollapsedStrip(panes, area, actions);
    }
    ImGui::PopStyleVar(2);
}

void Shell::DrawHideButtons(ShellState& state, AppActions& actions)
{
    // A trailing button in the tab bar of every dock node holding an open area's windows.
    PaneLayout& panes = state.settings->panes;
    std::vector<ImGuiID> amended;
    for (int a = 0; a < kPaneAreaCount; ++a)
    {
        const auto area = static_cast<PaneArea>(a);
        if (panes.IsCollapsed(area))
            continue;
        for (const char* name : kPaneWindows[a])
        {
            ImGuiWindow* window = ImGui::FindWindowByName(name);
            ImGuiDockNode* node = window != nullptr ? window->DockNode : nullptr;
            if (node == nullptr || std::find(amended.begin(), amended.end(), node->ID) != amended.end() || !ImGui::DockNodeBeginAmendTabBar(node))
                continue;
            amended.push_back(node->ID);
            const bool hide = DrawHideButton(a);
            ImGui::DockNodeEndAmendTabBar();
            if (hide)
            {
                panes.Toggle(area);
                actions.SettingsChanged();
            }
        }
    }
}

} // namespace gv::app

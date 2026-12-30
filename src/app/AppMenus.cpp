// The menu bar: running its commands each frame, and keeping its items' states and the window
// title up to date.

#include "app/App.hpp"

#include "app/Help.hpp"
#include "app/macos/FileDialog.hpp"
#include "app/macos/Menu.hpp"
#include "app_info.hpp"
#include "common/Profiler.hpp"

namespace gv::app {

void App::RunMenuCommands()
{
    for (int command : TakeMenuCommands())
    {
        if (m_renderJob)
            continue; // editing is locked while a video renders

        RunMenuCommand(command);
    }
}

void App::RunMenuCommand(int command)
{
    const int firstRecent = static_cast<int>(MenuCommand::OpenRecent);
    if (command >= firstRecent)
        return OpenRecentFile(static_cast<size_t>(command - firstRecent));

    switch (static_cast<MenuCommand>(command))
    {
        case MenuCommand::New:
            return NewPerformance();
        case MenuCommand::Open:
            return OpenChosenPerformance();
        case MenuCommand::Save:
            return SavePerformance();
        case MenuCommand::SaveAs:
            return SavePerformanceAs();
        case MenuCommand::Reload:
            return RevertPerformance();
        case MenuCommand::RenderVideo:
            m_openRenderDialogSeconds = DefaultRenderSeconds(DecodedTimelineSeconds());
            return;
        case MenuCommand::ExportSceneForWeb:
            return ExportSelectedSceneForWeb();
        case MenuCommand::Undo:
            return Undo();
        case MenuCommand::Redo:
            return Redo();
        case MenuCommand::AddScene:
            return AddSceneAfterSelected();
        case MenuCommand::DuplicateScene:
            return DuplicateSelectedScene();
        case MenuCommand::DeleteScene:
            return DeleteSelectedScene();
        case MenuCommand::TriggerSelected:
            return Trigger(m_selectedScene);
        case MenuCommand::Fullscreen:
            return ToggleFullscreen();
        case MenuCommand::OutputWindow:
            return ToggleOutput();
        case MenuCommand::ToggleLeftPanes:
            return TogglePaneArea(PaneArea::Left);
        case MenuCommand::ToggleRightPanes:
            return TogglePaneArea(PaneArea::Right);
        case MenuCommand::ToggleBottomPanes:
            return TogglePaneArea(PaneArea::Bottom);
        case MenuCommand::EditorView:
            m_editorView = !m_editorView;
            return;
        case MenuCommand::Graph3D:
            m_settings.graph3D = !m_settings.graph3D;
            m_settingsDirty = true;
            return;
        case MenuCommand::FocusMode:
            m_settings.panes.ToggleFocus();
            m_settingsDirty = true;
            return;
        case MenuCommand::ClearRecent:
            return ClearRecentFiles();
        case MenuCommand::RecordTrace:
            return RecordTraceForTenSeconds();
        case MenuCommand::OpenThemeFile:
            return OpenThemeFile();
        case MenuCommand::ResetTheme:
            return ResetTheme();
        case MenuCommand::LivePreview:
            return ToggleLivePreview();
        case MenuCommand::LivePreviewOnNetwork:
            return ToggleLivePreviewNetwork();
        case MenuCommand::ExplainEverything:
            return ToggleHelp();
        case MenuCommand::OpenRecent:
            return;
    }
}

void App::OpenRecentFile(size_t index)
{
    const auto& recent = m_settings.recentPerformances;
    if (index >= recent.size())
        return;

    // A copy: opening moves the file to the top of this list, which would pull the path out
    // from under a reference into it.
    OpenPerformance(std::filesystem::path{recent[index]});
}

void App::OpenChosenPerformance()
{
    const auto file = ChooseFile("Open Performance", {"json"});
    if (!file)
        return;

    OpenPerformance(*file);
}

/// A new scene after the selected one, starting from its first preset.
void App::AddSceneAfterSelected()
{
    auto edited = m_document.Get();
    const bool hasSelection = m_selectedScene >= 0;
    const auto preset = hasSelection
                            ? edited.scenes[static_cast<size_t>(m_selectedScene)].FirstPreset()
                            : std::filesystem::path();

    const int index = model::AddScene(edited, m_selectedScene, preset);
    if (index < 0)
        return;

    Edit(std::move(edited), "Add Scene", {});
    m_selectedScene = index;
}

void App::DuplicateSelectedScene()
{
    auto edited = m_document.Get();
    const int index = model::DuplicateScene(edited, m_selectedScene);
    if (index < 0)
        return;

    Edit(std::move(edited), "Duplicate Scene", {});
    m_selectedScene = index;
}

void App::DeleteSelectedScene()
{
    auto edited = m_document.Get();
    if (!model::DeleteScene(edited, m_selectedScene))
        return;

    Edit(std::move(edited), "Delete Scene", {});
}

void App::TogglePaneArea(PaneArea area)
{
    m_settings.panes.Toggle(area);
    m_settingsDirty = true;
}

void App::ClearRecentFiles()
{
    m_settings.recentPerformances.clear();
    SetRecentFiles({});
    SaveSettings();
}

void App::UpdateMenusAndTitle()
{
    GV_ZONE("Editor: menus and title");
    UpdateMenuStates();
    UpdateWindowTitle();
}

void App::UpdateMenuStates()
{
    const bool hasScene = m_selectedScene >= 0;
    const bool canRevert = !m_document.Path().empty() && m_document.IsDirty();
    SetMenuEnabled(MenuCommand::Undo, m_document.CanUndo());
    SetMenuEnabled(MenuCommand::Redo, m_document.CanRedo());
    SetMenuEnabled(MenuCommand::Reload, canRevert);
    SetMenuEnabled(MenuCommand::DuplicateScene, hasScene);
    SetMenuEnabled(MenuCommand::DeleteScene, hasScene);
    SetMenuEnabled(MenuCommand::TriggerSelected, hasScene);
    SetMenuEnabled(MenuCommand::ExportSceneForWeb, hasScene);

    SetMenuEnabled(MenuCommand::LivePreview, hasScene || m_livePreview);
    SetMenuChecked(MenuCommand::LivePreview, m_livePreview != nullptr);
    SetMenuChecked(MenuCommand::LivePreviewOnNetwork, m_settings.livePreviewOnNetwork);

    SetMenuChecked(MenuCommand::ExplainEverything, HelpStaysOn());
    SetMenuChecked(MenuCommand::OutputWindow, m_outputControl.IsTurnedOn());

    SetMenuChecked(MenuCommand::EditorView, m_editorView);
    SetMenuChecked(MenuCommand::Graph3D, m_settings.graph3D);

    const auto& panes = m_settings.panes;
    SetMenuChecked(MenuCommand::ToggleLeftPanes, !panes.IsCollapsed(PaneArea::Left));
    SetMenuChecked(MenuCommand::ToggleRightPanes, !panes.IsCollapsed(PaneArea::Right));
    SetMenuChecked(MenuCommand::ToggleBottomPanes, !panes.IsCollapsed(PaneArea::Bottom));
    SetMenuChecked(MenuCommand::FocusMode, panes.focus);

    SetUndoRedoLabels(m_document.UndoLabel(), m_document.RedoLabel());
}

/// "Show — Edited — Zebra", set only when it changes.
void App::UpdateWindowTitle()
{
    const std::string edited = m_document.IsDirty() ? " — Edited" : "";
    const std::string title = m_document.Title() + edited + " — " + app_info::kName;
    if (title == m_windowTitle)
        return;

    m_windowTitle = title;
    SDL_SetWindowTitle(m_editorWindow, title.c_str());
}

} // namespace gv::app

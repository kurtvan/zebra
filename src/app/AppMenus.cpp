// The menu bar: running its commands each frame, and keeping its items' states and the window
// title up to date.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "app/macos/Menu.hpp"
#include "app_info.hpp"

namespace gv::app {

void App::HandleMenuCommands(bool& running)
{
    using gv::app::MenuCommand;
    for (int command : gv::app::TakeMenuCommands())
    {
        if (m_renderJob)
            continue; // editing is locked while a video renders
        if (command >= static_cast<int>(MenuCommand::OpenRecent))
        {
            const size_t index = static_cast<size_t>(command - static_cast<int>(MenuCommand::OpenRecent));
            // A copy: opening moves the file to the top of this list, which would pull the path out
            // from under a reference into it.
            if (index < m_settings.recentPerformances.size())
                OpenPerformance(std::filesystem::path{m_settings.recentPerformances[index]});
            continue;
        }
        auto edited = m_document.Get();
        switch (static_cast<MenuCommand>(command))
        {
            case MenuCommand::New:
                NewPerformance();
                break;
            case MenuCommand::Open:
                if (auto file = gv::app::ChooseFile("Open Performance", {"json"}))
                    OpenPerformance(*file);
                break;
            case MenuCommand::Save:
                SavePerformance();
                break;
            case MenuCommand::SaveAs:
                SavePerformanceAs();
                break;
            case MenuCommand::Reload:
                RevertPerformance();
                break;
            case MenuCommand::RenderVideo:
                m_openRenderDialogSeconds = gv::app::DefaultRenderSeconds(DecodedTimelineSeconds());
                break;
            case MenuCommand::Undo:
                Undo();
                break;
            case MenuCommand::Redo:
                Redo();
                break;
            case MenuCommand::AddScene: {
                const auto preset = m_selectedScene >= 0 ? edited.scenes[static_cast<size_t>(m_selectedScene)].FirstPreset() : std::filesystem::path();
                if (const int index = gv::model::AddScene(edited, m_selectedScene, preset); index >= 0)
                {
                    Edit(std::move(edited), "Add Scene", {});
                    m_selectedScene = index;
                }
                break;
            }
            case MenuCommand::DuplicateScene:
                if (const int index = gv::model::DuplicateScene(edited, m_selectedScene); index >= 0)
                {
                    Edit(std::move(edited), "Duplicate Scene", {});
                    m_selectedScene = index;
                }
                break;
            case MenuCommand::DeleteScene:
                if (gv::model::DeleteScene(edited, m_selectedScene))
                    Edit(std::move(edited), "Delete Scene", {});
                break;
            case MenuCommand::TriggerSelected:
                Trigger(m_selectedScene);
                break;
            case MenuCommand::Fullscreen:
                ToggleFullscreen();
                break;
            case MenuCommand::ToggleLeftPanes:
                m_settings.panes.Toggle(gv::app::PaneArea::Left);
                m_settingsDirty = true;
                break;
            case MenuCommand::ToggleRightPanes:
                m_settings.panes.Toggle(gv::app::PaneArea::Right);
                m_settingsDirty = true;
                break;
            case MenuCommand::ToggleBottomPanes:
                m_settings.panes.Toggle(gv::app::PaneArea::Bottom);
                m_settingsDirty = true;
                break;
            case MenuCommand::FocusMode:
                m_settings.panes.ToggleFocus();
                m_settingsDirty = true;
                break;
            case MenuCommand::ClearRecent:
                m_settings.recentPerformances.clear();
                gv::app::SetRecentFiles({});
                SaveSettings();
                break;
            case MenuCommand::OpenRecent:
                break;
        }
    }
    (void) running;
}

void App::UpdateChrome()
{
    using gv::app::MenuCommand;
    const bool hasScene = m_selectedScene >= 0;
    gv::app::SetMenuEnabled(MenuCommand::Undo, m_document.CanUndo());
    gv::app::SetMenuEnabled(MenuCommand::Redo, m_document.CanRedo());
    gv::app::SetMenuEnabled(MenuCommand::Reload, !m_document.Path().empty() && m_document.IsDirty());
    gv::app::SetMenuEnabled(MenuCommand::DuplicateScene, hasScene);
    gv::app::SetMenuEnabled(MenuCommand::DeleteScene, hasScene);
    gv::app::SetMenuEnabled(MenuCommand::TriggerSelected, hasScene);
    gv::app::SetMenuChecked(MenuCommand::ToggleLeftPanes, !m_settings.panes.IsCollapsed(gv::app::PaneArea::Left));
    gv::app::SetMenuChecked(MenuCommand::ToggleRightPanes, !m_settings.panes.IsCollapsed(gv::app::PaneArea::Right));
    gv::app::SetMenuChecked(MenuCommand::ToggleBottomPanes, !m_settings.panes.IsCollapsed(gv::app::PaneArea::Bottom));
    gv::app::SetMenuChecked(MenuCommand::FocusMode, m_settings.panes.focus);
    gv::app::SetUndoRedoLabels(m_document.UndoLabel(), m_document.RedoLabel());

    const std::string title = m_document.Title() + (m_document.IsDirty() ? " \u2014 Edited" : "") + " \u2014 " + gv::app_info::kName;
    if (title != m_windowTitle)
    {
        m_windowTitle = title;
        SDL_SetWindowTitle(m_editorWindow, title.c_str());
    }
}

} // namespace gv::app

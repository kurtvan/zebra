// The open show: new, open, save, revert, edits and undo, the crash-recovery copy and
// File > Open Recent.

#include "app/App.hpp"

#include "app/macos/FileDialog.hpp"
#include "app/macos/Menu.hpp"
#include "common/log.hpp"
#include "common/paths.hpp"
#include "library/Library.hpp"
#include "model/PerformanceJson.hpp"

#include <fstream>

namespace gv::app {

void App::NewPerformance()
{
    if (!ConfirmDiscardChanges())
        return;
    LoadDocument(gv::model::Document());
    AddMessage("New performance.");
}

void App::OpenPerformance(const std::filesystem::path& file)
{
    if (!ConfirmDiscardChanges())
        return;
    auto result = gv::model::LoadPerformance(file);
    if (!result.ok)
    {
        m_issues = result.issues;
        AddMessage("Could not open " + file.string() + " (see the errors above).");
        GV_LOG_ERROR(kLogCategory, "could not open performance %s", file.c_str());
        return;
    }
    if (m_options.smoke && !m_options.smokeLayer.empty())
        ApplySmokeLayer(result.performance);
    LoadDocument(gv::model::Document(std::move(result.performance), file));
    m_issues = result.issues;
    m_settings.lastPerformance = file;
    AddRecent(file);
    SaveSettings();
    AddMessage("Opened " + file.filename().string() + ": " + std::to_string(m_document.Get().scenes.size()) + " scenes.");
}

void App::SavePerformance()
{
    if (m_document.Path().empty())
    {
        SavePerformanceAs();
        return;
    }
    SaveTo(m_document.Path());
}

void App::SavePerformanceAs()
{
    if (auto file = gv::app::ChooseSaveFile("Save Performance", m_document.Title() + ".json", "json"))
        SaveTo(*file);
}

void App::RevertPerformance()
{
    if (m_document.Path().empty())
        return;
    const auto path = m_document.Path();
    if (m_document.IsDirty())
    {
        // Reverting is the explicit "discard": no save prompt, but mark clean so OpenPerformance doesn't ask.
        m_document.MarkSaved(path);
    }
    OpenPerformance(path);
}

void App::Edit(gv::model::Performance edited, const std::string& label, const std::string& coalesceKey)
{
    const auto before = gv::library::ShowFiles(m_document.Get());
    m_document.Edit(std::move(edited), label, coalesceKey);
    SyncEngine();
    RecordAddedFiles(before);
}

void App::EndEdit()
{
    m_document.EndCoalescing();
}

auto App::EditGraph(int scene, const std::function<void(gv::model::Graph&)>& edit, const std::string& label, const std::string& coalesceKey)
    -> std::vector<gv::model::GraphError>
{
    const auto before = gv::library::ShowFiles(m_document.Get());
    auto errors = gv::model::TryEditGraph(m_document, scene, edit, label, coalesceKey);
    if (errors.empty())
    {
        SyncEngine();
        RecordAddedFiles(before);
    }
    return errors;
}

void App::Undo()
{
    m_document.Undo();
    SyncEngine();
}

void App::Redo()
{
    m_document.Redo();
    SyncEngine();
}

void App::LoadDocument(gv::model::Document document)
{
    m_document = std::move(document);
    m_selectedScene = m_document.Get().scenes.empty() ? -1 : 0;
    m_issues.clear();
    SDL_GL_MakeCurrent(m_editorWindow, m_editorContext); // video sources convert frames on this context
    UpdateRenderSize(); // before preparing, so the lanes don't prepare at the old size
    m_video.Load(m_document.Get());
    m_engine.LoadPerformance(m_document.Get());
    m_player.Pause();
    m_player.Seek(0.0);
    m_player.SetLoop(0.0, 0.0);
    SyncTimeline();
    m_syncedRevision = m_document.Revision();
}

void App::SaveTo(const std::filesystem::path& file)
{
    const auto issues = gv::model::Validate(m_document.Get());
    bool hasErrors = false;
    for (const auto& issue : issues)
        hasErrors = hasErrors || issue.severity == gv::model::Issue::Severity::Error;
    if (hasErrors)
    {
        m_issues = issues;
        AddMessage("Not saved: fix the problems listed above first.");
        return;
    }
    const auto backup = gv::model::BackupOlderFormat(file);
    if (auto error = gv::model::SavePerformance(m_document.Get(), file); !error.empty())
    {
        AddMessage("Could not save: " + error);
        return;
    }
    if (!backup.empty())
        AddMessage("Saved in the new format. The old file was kept as " + backup.filename().string() + " for older versions of the app.");
    m_document.MarkSaved(file);
    m_settings.lastPerformance = file;
    AddRecent(file);
    SaveSettings();
    DeleteRecovery();
    AddMessage("Saved " + file.filename().string() + ".");
}

auto App::ConfirmDiscardChanges() -> bool
{
    if (!m_document.IsDirty() || m_options.smoke)
        return true;
    switch (gv::app::AskToSaveChanges(m_document.Title()))
    {
        case gv::app::SaveChoice::Save:
            SavePerformance();
            return !m_document.IsDirty();
        case gv::app::SaveChoice::DontSave:
            DeleteRecovery();
            return true;
        case gv::app::SaveChoice::Cancel:
            return false;
    }
    return false;
}

void App::AddRecent(std::filesystem::path file) // a copy: callers may pass a path from this very list
{
    auto& recent = m_settings.recentPerformances;
    recent.erase(std::remove(recent.begin(), recent.end(), file), recent.end());
    recent.insert(recent.begin(), file);
    if (recent.size() > kMaxRecent)
        recent.resize(kMaxRecent);
    gv::app::SetRecentFiles(recent);
}

auto App::RecoveryFile() const -> std::filesystem::path
{
    return gv::paths::ApplicationSupportDir() / "recovery.json";
}

void App::WriteRecovery()
{
    if (!m_document.IsDirty() || (m_options.smoke && !m_options.smokeCrash))
        return;
    gv::model::SavePerformance(m_document.Get(), RecoveryFile());
    std::ofstream(RecoveryFile().string() + ".path") << m_document.Path().string();
}

void App::DeleteRecovery()
{
    std::error_code ec;
    std::filesystem::remove(RecoveryFile(), ec);
    std::filesystem::remove(RecoveryFile().string() + ".path", ec);
}

void App::RestoreRecovery()
{
    std::error_code ec;
    if (!std::filesystem::exists(RecoveryFile(), ec))
        return;
    auto result = gv::model::LoadPerformance(RecoveryFile());
    std::string path;
    std::getline(std::ifstream(RecoveryFile().string() + ".path"), path);
    if (!result.ok)
    {
        DeleteRecovery();
        return;
    }
    auto recovered = result.performance;
    LoadDocument(gv::model::Document(std::move(result.performance), path));
    m_document.Edit(std::move(recovered), "Recover Unsaved Changes"); // marks it unsaved
    m_syncedRevision = m_document.Revision();
    AddMessage("Recovered unsaved changes from your last session. Save to keep them, or File > Revert to Saved to discard them.");
    GV_LOG_INFO(kLogCategory, "recovered \"%s\" (unsaved: %d) from %s", m_document.Title().c_str(), m_document.IsDirty(), RecoveryFile().c_str());
}

} // namespace gv::app
